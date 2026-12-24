# Shared settings for EliOS tools. Sourced, not run.
ELIOS_TOP=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${ELIOS_WORK:-$ELIOS_TOP/.work}
# The Alpine branch of Orchard's own Alpine image (its system/Containerfile). Keep them equal.
ALPINE_BRANCH=v3.24
ALPINE_VERSION=3.24.4
ALPINE_MIRROR=https://dl-cdn.alpinelinux.org/alpine
SHA_x86_64=cdaa38cb8de3537967ee5b6c9b6cd00cc962da2b018e6eea48696bb274923012
SHA_aarch64=4b14c18f7e90a063b61462ea1462a5732c154bf6adad594974fe6487cd98a8de
DEVROOT=$WORK/devroot      # x86-64 Alpine: compilers, Qt tools, QEMU
SYSROOT=$WORK/sysroot      # arm64 Alpine: headers and libraries to link against

# Run a command inside the x86-64 build root. No root rights needed (bubblewrap).
# The project is at /src, the work directory at /work.
in_devroot() {
    bwrap --bind "$DEVROOT" / --dev /dev --proc /proc --tmpfs /tmp \
        --bind "$ELIOS_TOP" /src --bind "$WORK" /work \
        --ro-bind /etc/resolv.conf /etc/resolv.conf \
        --unshare-user --uid 0 --gid 0 --unshare-pid --die-with-parent \
        --clearenv --setenv PATH /usr/lib/qt6/bin:/usr/sbin:/usr/bin:/sbin:/bin \
        --setenv HOME /tmp --setenv LANG C.UTF-8 --chdir /src "${BWRAP_EXTRA[@]}" "$@"
}
BWRAP_EXTRA=()
# A program that is killed inside bubblewrap leaves only a number behind. Never fail without a word.
# (Sets no variable: the scripts have their own.)
trap 'echo "$0: line $LINENO failed with status $?" >&2' ERR
