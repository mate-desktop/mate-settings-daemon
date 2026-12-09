#!/usr/bin/bash

set -eo pipefail

# Use grouped output messages
infobegin() {
	echo "::group::${1}"
}
infoend() {
	echo "::endgroup::"
}

# Required packages on Fedora
requires=(
	ccache # Use ccache to speed up build
)

requires+=(
	autoconf-archive
	dconf-devel
	desktop-file-utils
	gcc
	gcc-c++
	git
	gtk3-devel
	gtk-layer-shell-devel
	iso-codes-devel
	libayatana-appindicator-gtk3-devel
	libSM-devel
	libcanberra-devel
	libmatekbd-devel
	libmatemixer-devel
	libnotify-devel
	make
	mate-common
	mate-desktop-devel
	nss-devel
	polkit-devel
	pulseaudio-libs-devel
	redhat-rpm-config
	libxcb-devel
	wayland-protocols-devel
)

infobegin "Update system"
dnf update -y
infoend

infobegin "Install dependency packages"
dnf install -y ${requires[@]}
infoend
