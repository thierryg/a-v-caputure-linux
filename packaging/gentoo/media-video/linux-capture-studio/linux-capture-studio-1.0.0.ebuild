# Distributed under the terms of the MIT license
EAPI=8

inherit cmake xdg

DESCRIPTION="Screen capture and video recording for the Linux desktop"
HOMEPAGE="https://github.com/thierryg/a-v-caputure-linux"
# package.sh writes this archive; copy it to DISTDIR.
SRC_URI="${P}.tar.gz"

LICENSE="MIT"
SLOT="0"
KEYWORDS="~amd64 ~arm64"
IUSE="alsa avif jack pipewire test wayland webp"
RESTRICT="fetch !test? ( test )"

RDEPEND="
	dev-qt/qtbase:6[dbus,gui,widgets,X]
	media-libs/libjpeg-turbo:=
	media-libs/libpng:=
	media-libs/libpulse
	media-libs/tiff:=
	media-video/ffmpeg:=
	sys-libs/zlib
	x11-libs/libxcb:=
	x11-libs/xcb-util-keysyms
	alsa? ( media-libs/alsa-lib )
	avif? ( media-libs/libavif:= )
	jack? ( virtual/jack )
	pipewire? ( media-video/pipewire:= )
	wayland? ( dev-libs/wayland dev-qt/qtwayland:6 )
	webp? ( media-libs/libwebp:= )
"
DEPEND="${RDEPEND}
	x11-base/xorg-proto
	test? ( dev-cpp/gtest )
"
BDEPEND="
	dev-qt/qttools:6[linguist]
	virtual/pkgconfig
	wayland? ( dev-util/wayland-scanner )
"

pkg_nofetch() {
	einfo "Run scripts/package.sh gentoo in the source tree and copy ${P}.tar.gz to DISTDIR."
}

src_configure() {
	local mycmakeargs=(
		-DLCS_MANAGE_DEPS=OFF
		-DLCS_BUILD_TESTS=$(usex test)
		-DLCS_WITH_ALSA=$(usex alsa ON OFF)
		-DLCS_WITH_AVIF=$(usex avif ON OFF)
		-DLCS_WITH_JACK=$(usex jack ON OFF)
		-DLCS_WITH_PIPEWIRE=$(usex pipewire ON OFF)
		-DLCS_WITH_WAYLAND=$(usex wayland ON OFF)
		-DLCS_WITH_WEBP=$(usex webp ON OFF)
	)
	cmake_src_configure
}

src_test() {
	cmake_src_test -L '^unit$'
}

src_install() {
	cmake_src_install
	# Portage removes the program, not the script of the source installer.
	rm "${ED}/usr/bin/linux-capture-studio-uninstall" || die
}
