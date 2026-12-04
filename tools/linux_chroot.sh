#!/bin/sh
# @file linux_chroot.sh
# @brief Exécute une commande dans le chroot Ubuntu 24.04 de recette Linux (N7.0), hébergé par une
#        distribution WSL2 : monte /proc, /sys, /dev, /dev/pts, /tmp/.X11-unix et le disque du
#        dépôt (/mnt/<lettre>) au même chemin, puis lance la commande en root.
#
# Usage (depuis Windows) :
#   wsl -d Ubuntu-22.04 -u root -- sh /mnt/d/.../tools/linux_chroot.sh [--root /srv/noble] cmd...
# Le chroot se crée une fois avec debootstrap (voir docs/BUILD.md, section Linux N7).
set -eu

ROOT=/srv/noble
if [ "${1:-}" = "--root" ]; then
    ROOT=$2
    shift 2
fi
if [ ! -x "$ROOT/bin/sh" ]; then
    echo "Chroot absent : $ROOT (créer avec debootstrap, voir docs/BUILD.md)" >&2
    exit 2
fi

# Monte une source sur une cible du chroot si elle n'y est pas déjà montée.
# $1 : options de mount, $2 : source, $3 : cible relative au chroot.
bind() {
    mkdir -p "$ROOT$3"
    if ! mountpoint -q "$ROOT$3"; then
        mount $1 "$2" "$ROOT$3"
    fi
}

bind "-t proc" proc /proc
bind "--rbind" /sys /sys
bind "--rbind" /dev /dev
bind "--bind" /tmp /tmp
for drive in /mnt/?; do
    [ -d "$drive" ] && bind "--bind" "$drive" "$drive"
done
cp /etc/resolv.conf "$ROOT/etc/resolv.conf" 2>/dev/null || true

exec chroot "$ROOT" /usr/bin/env -i HOME=/root TERM="${TERM:-xterm}" LANG=C.UTF-8 \
    PATH=/opt/tinytracks-venv/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin \
    "$@"
