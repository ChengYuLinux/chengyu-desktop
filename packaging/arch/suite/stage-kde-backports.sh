#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail

# Invoked by build.py with private, checksum-verified build inputs.
work=$1
inputs=$2
stages=$3
weather_archive=$4
keyboard_archive=$5
emoji_archive=$6
gtk_archive=$7
xsettingsd_archive=$8
gtk_patch=$9
gtk_private_helper_patch=${10}
xsettingsd_patch=${11}

startup_object=$(cc -print-file-name=Scrt1.o)
linker_flags=${LDFLAGS:-}
if [[ -n ${CHENGYU_GLIBC_CRT_DIR:-} ]]; then
    startup_object="$CHENGYU_GLIBC_CRT_DIR/Scrt1.o"
    linker_flags+=" -B\"$CHENGYU_GLIBC_CRT_DIR/\""
fi
if [[ ! -r $startup_object ]] || LC_ALL=C readelf -n "$startup_object" | grep -E 'x86 ISA needed:.*x86-64-v[234]' >/dev/null; then
    printf '%s\n' 'Use baseline x86-64 glibc startup objects or set CHENGYU_GLIBC_CRT_DIR.' >&2
    exit 1
fi
export CFLAGS="${CFLAGS:-} -march=x86-64 -mtune=generic"
export CXXFLAGS="${CXXFLAGS:-} -march=x86-64 -mtune=generic"

unpack() {
    local name=$1 archive=$2
    mkdir -p "$work/$name"
    bsdtar -xf "$inputs/$archive" -C "$work/$name" --strip-components 1
}

configure() {
    local name=$1 source=$2
    shift 2
    cmake -S "$source" -B "$work/$name-build" -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DKDE_INSTALL_USE_QT_SYS_PATHS=ON \
        -DKDE_INSTALL_PLUGINDIR=lib/qt6/plugins \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_SKIP_INSTALL_RPATH=ON \
        -DCMAKE_EXE_LINKER_FLAGS="$linker_flags" \
        -DCMAKE_CXX_COMPILER_LAUNCHER="${CHENGYU_COMPILER_LAUNCHER:-}" \
        -DBUILD_TESTING=OFF "$@"
    cmake --build "$work/$name-build" --parallel "${CHENGYU_JOBS:-4}"
    DESTDIR="$stages/$name" cmake --install "$work/$name-build"
}

unpack kdeplasma-addons "$weather_archive"
unpack plasma-keyboard "$keyboard_archive"
unpack kemoji "$emoji_archive"
unpack kde-gtk-config "$gtk_archive"
unpack xsettingsd "$xsettingsd_archive"

# Only weather comes from the newer add-ons revision. Stock provides the other add-ons.
weather="$work/kdeplasma-addons"
mkdir -p "$work/weather-source"
awk '/^find_package\(Corrosion REQUIRED\)/ { found = 1; exit } { print } END { if (!found) exit 1 }' \
    "$weather/CMakeLists.txt" > "$work/weather-source/CMakeLists.txt"
printf '\nadd_subdirectory("${WEATHER_SOURCE}/applets/weather" weather)\n' >> "$work/weather-source/CMakeLists.txt"
configure kdeplasma-addons "$work/weather-source" "-DWEATHER_SOURCE=$weather"
for po in "$weather"/po/*/plasma_applet_org.kde.plasma.weather.po; do
    locale=$(basename "$(dirname "$po")")
    translation="$stages/kdeplasma-addons/usr/share/locale/$locale/LC_MESSAGES"
    mkdir -p "$translation"
    msgfmt --output-file="$translation/plasma_applet_org.kde.plasma.weather.mo" "$po"
done

patch -d "$work/xsettingsd" -Np1 -i "$inputs/$xsettingsd_patch"
cmake -S "$work/xsettingsd" -B "$work/xsettingsd-build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_SKIP_INSTALL_RPATH=ON \
    -DCMAKE_EXE_LINKER_FLAGS="$linker_flags" \
    -DCMAKE_CXX_COMPILER_LAUNCHER="${CHENGYU_COMPILER_LAUNCHER:-}" -DBUILD_TESTING=OFF
cmake --build "$work/xsettingsd-build" --target xsettingsd --parallel "${CHENGYU_JOBS:-4}"
install -Dm755 "$work/xsettingsd-build/xsettingsd" "$stages/xsettingsd/usr/lib/chengyu/xsettingsd"
install -Dm644 "$work/xsettingsd/LICENSE" "$stages/xsettingsd/usr/share/licenses/chengyu-runtime/xsettingsd/LICENSE"

patch -d "$work/kde-gtk-config" -Np1 -i "$inputs/$gtk_patch"
patch -d "$work/kde-gtk-config" -Np1 -i "$inputs/$gtk_private_helper_patch"
configure kde-gtk-config "$work/kde-gtk-config" \
    -DCMAKE_BUILD_TYPE=None -DKDE_INSTALL_LIBEXECDIR=lib

configure kemoji "$work/kemoji"
kemoji_prefix="$stages/kemoji/usr"
QML_IMPORT_PATH="$kemoji_prefix/lib/qt6/qml${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}" \
QML2_IMPORT_PATH="$kemoji_prefix/lib/qt6/qml${QML2_IMPORT_PATH:+:$QML2_IMPORT_PATH}" \
LD_LIBRARY_PATH="$kemoji_prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    configure plasma-keyboard "$work/plasma-keyboard" "-DCMAKE_PREFIX_PATH=$kemoji_prefix"
