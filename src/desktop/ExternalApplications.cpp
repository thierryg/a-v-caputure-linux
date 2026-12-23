// SPDX-License-Identifier: MIT
#include "desktop/ExternalApplications.h"

#include "core/Handle.h"
#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QDesktopServices>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <fcntl.h>
#include <functional>

namespace lcs {
namespace {

/// Values of one group of a desktop-style key file.
QHash<QString, QString> readGroup(const QString& path, const QString& group) {
    QHash<QString, QString> values;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return values;
    }
    const QString header = QLatin1Char('[') + group + QLatin1Char(']');
    bool inside = false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            if (inside) {
                break;
            }
            inside = line == header;
        } else if (const auto equals = line.indexOf(QLatin1Char('='));
                   inside && equals > 0 && !line.startsWith(QLatin1Char('#'))) {
            values.insert(line.left(equals).trimmed(), line.mid(equals + 1).trimmed());
        }
    }
    return values;
}

QStringList listOf(const QString& value) {
    return value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
}

/// Resolves the escapes that every string value may contain.
QString unescaped(const QString& value) {
    QString result;
    for (qsizetype i = 0; i < value.size(); ++i) {
        if (value[i] != QLatin1Char('\\') || i + 1 == value.size()) {
            result += value[i];
            continue;
        }
        const QChar next = value[++i];
        if (next == QLatin1Char('s')) {
            result += QLatin1Char(' ');
        } else if (next == QLatin1Char('n')) {
            result += QLatin1Char('\n');
        } else if (next == QLatin1Char('t')) {
            result += QLatin1Char('\t');
        } else if (next == QLatin1Char('r')) {
            result += QLatin1Char('\r');
        } else {
            result += next;
        }
    }
    return result;
}

QString localizedName(const QHash<QString, QString>& entry) {
    const QString locale = QLocale().name();
    for (const QString& code : {locale, locale.section(QLatin1Char('_'), 0, 0)}) {
        const auto name = entry.constFind(QStringLiteral("Name[%1]").arg(code));
        if (name != entry.constEnd()) {
            return unescaped(*name);
        }
    }
    return unescaped(entry.value(QStringLiteral("Name")));
}

using Entry = QHash<QString, QString>;

/// False for entries that are deleted, need a terminal, or belong to a missing program.
bool isUsable(const Entry& entry) {
    const auto isTrue = [&entry](const char* key) {
        return entry.value(QLatin1String(key)) == QLatin1String("true");
    };
    const QString tryExec = unescaped(entry.value(QStringLiteral("TryExec")));
    return !isTrue("Hidden") && !isTrue("Terminal") &&
           !entry.value(QStringLiteral("Exec")).isEmpty() &&
           (tryExec.isEmpty() || !QStandardPaths::findExecutable(tryExec).isEmpty());
}

ExternalApplication applicationFrom(const Entry& entry, const QString& id, const QString& path) {
    return {id, localizedName(entry), unescaped(entry.value(QStringLiteral("Icon"))),
            unescaped(entry.value(QStringLiteral("Exec"))), path};
}

struct Associations {
    QStringList preferred; ///< Defaults, then added associations.
    QStringList removed;
};

Associations associationsOf(const QString& type) {
    QStringList files = QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation,
                                                  QStringLiteral("mimeapps.list"));
    files += QStandardPaths::locateAll(QStandardPaths::ApplicationsLocation,
                                       QStringLiteral("mimeapps.list"));
    Associations result;
    QStringList added;
    for (const QString& file : files) {
        result.preferred +=
            listOf(readGroup(file, QStringLiteral("Default Applications")).value(type));
        added += listOf(readGroup(file, QStringLiteral("Added Associations")).value(type));
        result.removed +=
            listOf(readGroup(file, QStringLiteral("Removed Associations")).value(type));
    }
    result.preferred += added;
    return result;
}

/// Splits an Exec value; inside double quotes, a backslash protects the next character.
QStringList splitExec(const QString& exec) {
    QStringList words;
    QString word;
    bool quoted = false;
    bool started = false;
    for (qsizetype i = 0; i < exec.size(); ++i) {
        const QChar c = exec[i];
        if (c == QLatin1Char('"')) {
            quoted = !quoted;
            started = true;
        } else if (quoted && c == QLatin1Char('\\') && i + 1 < exec.size()) {
            word += exec[++i];
        } else if (!quoted && c.isSpace()) {
            if (started) {
                words << word;
            }
            word.clear();
            started = false;
        } else {
            word += c;
            started = true;
        }
    }
    if (started) {
        words << word;
    }
    return words;
}

/// Calls a D-Bus method without blocking the interface; \p fallback runs if it fails.
void callOrElse(const QDBusMessage& message, std::function<void()> fallback) {
    auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message),
                                                QCoreApplication::instance());
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher,
                     [watcher, fallback = std::move(fallback)] {
                         if (watcher->isError()) {
                             logInfo("desktop.open", "a desktop service did not answer",
                                     {{"error", watcher->error().message().toStdString()}});
                             fallback();
                         }
                         watcher->deleteLater();
                     });
}

/// The portal also works from a sandbox, where the other applications are not visible.
void callPortal(const QString& method, const QString& file, const QVariantMap& options,
                std::function<void()> fallback) {
    const UniqueFd descriptor(::open(QFile::encodeName(file).constData(), O_RDONLY | O_CLOEXEC));
    if (!descriptor.valid()) {
        fallback();
        return;
    }
    auto message =
        QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                       QStringLiteral("/org/freedesktop/portal/desktop"),
                                       QStringLiteral("org.freedesktop.portal.OpenURI"), method);
    message << QString() << QVariant::fromValue(QDBusUnixFileDescriptor(descriptor.get()))
            << options;
    callOrElse(message, std::move(fallback));
}

} // namespace

QVector<ExternalApplication> applicationsFor(const QString& file) {
    const QMimeType mime = QMimeDatabase().mimeTypeForFile(file);
    const QStringList types = QStringList(mime.name()) + mime.aliases();
    const Associations associations = associationsOf(mime.name());

    QVector<ExternalApplication> found;
    QSet<QString> seen; // An entry in the home directory hides the one of the system.
    for (const QString& root :
         QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        QDirIterator files(root, {QStringLiteral("*.desktop")}, QDir::Files,
                           QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (files.hasNext()) {
            const QString path = files.next();
            const QString id =
                path.mid(root.size() + 1).replace(QLatin1Char('/'), QLatin1Char('-'));
            if (seen.contains(id)) {
                continue;
            }
            seen.insert(id);
            const auto entry = readGroup(path, QStringLiteral("Desktop Entry"));
            const QStringList supported = listOf(entry.value(QStringLiteral("MimeType")));
            const bool declared =
                std::any_of(types.begin(), types.end(),
                            [&supported](const QString& type) { return supported.contains(type); });
            if ((!declared && !associations.preferred.contains(id)) ||
                associations.removed.contains(id) || !isUsable(entry) ||
                id == QLatin1String(project::kApplicationId) + QStringLiteral(".desktop")) {
                continue;
            }
            found.append(applicationFrom(entry, id, path));
        }
    }
    const auto rank = [&associations](const ExternalApplication& application) {
        const auto index = associations.preferred.indexOf(application.id);
        return index < 0 ? associations.preferred.size() : index;
    };
    std::sort(found.begin(), found.end(), [&rank](const auto& a, const auto& b) {
        const auto left = rank(a);
        const auto right = rank(b);
        return left != right ? left < right : a.name.localeAwareCompare(b.name) < 0;
    });
    return found;
}

std::optional<ExternalApplication> findApplication(const QStringList& ids) {
    for (const QString& id : ids) {
        const QString path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id);
        if (path.isEmpty()) {
            continue;
        }
        if (const auto entry = readGroup(path, QStringLiteral("Desktop Entry")); isUsable(entry)) {
            return applicationFrom(entry, id, path);
        }
    }
    return std::nullopt;
}

QStringList commandLine(const ExternalApplication& application, const QString& file) {
    QStringList result;
    bool passed = false;
    for (const QString& word : splitExec(application.exec)) {
        if (word == QLatin1String("%i")) {
            if (!application.icon.isEmpty()) {
                result << QStringLiteral("--icon") << application.icon;
            }
            continue;
        }
        QString expanded;
        for (qsizetype i = 0; i < word.size(); ++i) {
            if (word[i] != QLatin1Char('%') || i + 1 == word.size()) {
                expanded += word[i];
                continue;
            }
            switch (word[++i].unicode()) {
            case 'f':
            case 'F':
                expanded += file;
                passed = true;
                break;
            case 'u':
            case 'U':
                expanded += QString::fromLatin1(QUrl::fromLocalFile(file).toEncoded());
                passed = true;
                break;
            case 'c':
                expanded += application.name;
                break;
            case 'k':
                expanded += application.entryPath;
                break;
            case '%':
                expanded += QLatin1Char('%');
                break;
            default: // Deprecated codes expand to nothing.
                break;
            }
        }
        if (!expanded.isEmpty() || word.isEmpty()) {
            result << expanded;
        }
    }
    if (!passed) {
        result << file;
    }
    return result;
}

Status openWith(const ExternalApplication& application, const QString& file) {
    QStringList command = commandLine(application, file);
    const QString program = command.takeFirst();
    // The AppArmor profile permits other programs only through the launchers of the desktop.
    if (QProcess::startDetached(program, command) ||
        QProcess::startDetached(QStringLiteral("gio"),
                                {QStringLiteral("launch"), application.entryPath, file})) {
        return {};
    }
    return Error(ErrorCode::Internal, "cannot start " + program.toStdString());
}

void openWithChooser(const QString& file) {
    callPortal(QStringLiteral("OpenFile"), file, {{QStringLiteral("ask"), true}},
               [file] { QDesktopServices::openUrl(QUrl::fromLocalFile(file)); });
}

void showInFileManager(const QString& file) {
    const QString name = QStringLiteral("org.freedesktop.FileManager1");
    auto message = QDBusMessage::createMethodCall(
        name, QStringLiteral("/org/freedesktop/FileManager1"), name, QStringLiteral("ShowItems"));
    message << QStringList(QString::fromLatin1(QUrl::fromLocalFile(file).toEncoded())) << QString();
    callOrElse(message, [file] {
        callPortal(QStringLiteral("OpenDirectory"), file, {}, [file] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath()));
        });
    });
}

} // namespace lcs
