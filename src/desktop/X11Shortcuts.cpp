// SPDX-License-Identifier: MIT
#include "core/Handle.h"
#include "core/Logger.h"
#include "desktop/GlobalShortcuts.h"

#include <QKeySequence>
#include <QSocketNotifier>
#include <array>
#include <vector>
// xcb_keysyms.h predates C++ and is safe to include as is.
#include <xcb/xcb.h>
#include <xcb/xcb_keysyms.h>

namespace lcs {
namespace {

constexpr std::uint16_t kSuper = XCB_MOD_MASK_4;
constexpr std::uint16_t kAlt = XCB_MOD_MASK_1;
constexpr std::uint16_t kNumLock = XCB_MOD_MASK_2;
/// Lock keys are part of the X11 modifier state, so each combination is grabbed.
constexpr std::array<std::uint16_t, 4> kLockVariants{0, XCB_MOD_MASK_LOCK, kNumLock,
                                                     XCB_MOD_MASK_LOCK | kNumLock};

class X11Shortcuts final : public IGlobalShortcuts {
public:
    explicit X11Shortcuts(CHandle<xcb_connection_t, xcb_disconnect> connection)
        : connection_(std::move(connection)), symbols_(xcb_key_symbols_alloc(connection_.get())),
          root_(xcb_setup_roots_iterator(xcb_get_setup(connection_.get())).data->root),
          notifier_(xcb_get_file_descriptor(connection_.get()), QSocketNotifier::Read) {
        QObject::connect(&notifier_, &QSocketNotifier::activated, this, [this] { readEvents(); });
    }

    std::map<QString, QString> setBindings(const std::vector<ShortcutBinding>& bindings) override {
        xcb_ungrab_key(connection_.get(), XCB_GRAB_ANY, root_, XCB_MOD_MASK_ANY);
        grabs_.clear();
        std::map<QString, QString> failures;
        for (const auto& binding : bindings) {
            if (binding.sequence.isEmpty()) {
                continue;
            }
            const auto key = toX11Key(binding.sequence);
            if (!key) {
                failures[binding.action] = tr("The key sequence is not supported.");
            } else if (!grab(*key, binding.action)) {
                failures[binding.action] = tr("The key is already used by another application.");
            }
        }
        xcb_flush(connection_.get());
        return failures;
    }

    QString mechanism() const override { return QStringLiteral("X11 XGrabKey"); }

private:
    struct Grab {
        xcb_keycode_t keycode;
        std::uint16_t modifiers;
        QString action;
    };

    bool grab(const X11Key& key, const QString& action) {
        const MallocHandle<xcb_keycode_t> codes(
            xcb_key_symbols_get_keycode(symbols_.get(), key.keysym));
        if (!codes || codes.get()[0] == XCB_NO_SYMBOL) {
            return false;
        }
        const xcb_keycode_t code = codes.get()[0];
        for (const auto lock : kLockVariants) {
            const MallocHandle<xcb_generic_error_t> error(xcb_request_check(
                connection_.get(),
                xcb_grab_key_checked(connection_.get(), 0, root_,
                                     static_cast<std::uint16_t>(key.modifiers | lock), code,
                                     XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC)));
            if (error) { // BadAccess: the combination belongs to another client.
                for (const auto undo : kLockVariants) {
                    xcb_ungrab_key(connection_.get(), code, root_,
                                   static_cast<std::uint16_t>(key.modifiers | undo));
                }
                return false;
            }
        }
        grabs_.push_back({code, key.modifiers, action});
        return true;
    }

    void readEvents() {
        while (
            const MallocHandle<xcb_generic_event_t> event{xcb_poll_for_event(connection_.get())}) {
            constexpr std::uint8_t kSentEventBit = 0x80;
            // Events synthesized by other clients keep the high bit and are ignored.
            if ((event->response_type & kSentEventBit) != 0 ||
                event->response_type != XCB_KEY_PRESS) {
                continue;
            }
            const auto* press = reinterpret_cast<const xcb_key_press_event_t*>(event.get());
            constexpr std::uint16_t kRelevant =
                XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | kAlt | kSuper;
            for (const auto& grab : grabs_) {
                if (grab.keycode == press->detail && grab.modifiers == (press->state & kRelevant)) {
                    emit activated(grab.action);
                }
            }
        }
        if (xcb_connection_has_error(connection_.get()) != 0) {
            notifier_.setEnabled(false);
            logWarning("desktop.shortcuts", "the X11 shortcut connection was lost");
        }
    }

    CHandle<xcb_connection_t, xcb_disconnect> connection_;
    CHandle<xcb_key_symbols_t, xcb_key_symbols_free> symbols_;
    xcb_window_t root_;
    QSocketNotifier notifier_;
    std::vector<Grab> grabs_;
};

} // namespace

std::optional<X11Key> toX11Key(const QString& sequence) {
    const QKeySequence parsed = QKeySequence::fromString(sequence, QKeySequence::PortableText);
    if (parsed.count() != 1) {
        return std::nullopt;
    }
    const QKeyCombination combination = parsed[0];
    X11Key key;
    const auto modifiers = combination.keyboardModifiers();
    if (modifiers.testFlag(Qt::ShiftModifier))
        key.modifiers |= XCB_MOD_MASK_SHIFT;
    if (modifiers.testFlag(Qt::ControlModifier))
        key.modifiers |= XCB_MOD_MASK_CONTROL;
    if (modifiers.testFlag(Qt::AltModifier))
        key.modifiers |= kAlt;
    if (modifiers.testFlag(Qt::MetaModifier))
        key.modifiers |= kSuper;

    constexpr std::uint32_t kXkPrint = 0xff61;
    constexpr std::uint32_t kXkF1 = 0xffbe;
    const int code = combination.key();
    if (code == Qt::Key_Print || code == Qt::Key_SysReq) {
        key.keysym = kXkPrint;
    } else if (code >= Qt::Key_F1 && code <= Qt::Key_F35) {
        key.keysym = kXkF1 + static_cast<std::uint32_t>(code - Qt::Key_F1);
    } else if (code >= Qt::Key_A && code <= Qt::Key_Z) {
        key.keysym = static_cast<std::uint32_t>(code - Qt::Key_A + 'a');
    } else if (code >= Qt::Key_Space && code <= Qt::Key_AsciiTilde) {
        key.keysym = static_cast<std::uint32_t>(code); // Latin-1 keysyms equal their code point.
    } else {
        return std::nullopt;
    }
    return key;
}

Result<std::unique_ptr<IGlobalShortcuts>> createX11Shortcuts() {
    CHandle<xcb_connection_t, xcb_disconnect> connection(xcb_connect(nullptr, nullptr));
    if (xcb_connection_has_error(connection.get()) != 0) {
        return Error(ErrorCode::UnsupportedDisplay, "cannot open an X11 connection for shortcuts");
    }
    return std::unique_ptr<IGlobalShortcuts>(std::make_unique<X11Shortcuts>(std::move(connection)));
}

} // namespace lcs
