# Zule development and CI image: the source of truth for host tools. It pins the
# tools that affect results; requirements-dev.txt pins the Python-installed ones
# (CMake, Ninja, clang-format, and the schedule tool's dependencies), which are
# installed from that file rather than duplicated here. Build from the
# repository root:
#
#   docker build -f .devcontainer/Dockerfile -t zule-dev .
FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive

# Pinned: the host compiler, the Arm GNU toolchain and its C library, newlib,
# Cppcheck, QEMU, and Python. Supporting packages, such as certificates and git,
# follow the release's updates.
#
# The packages from the release's updates — QEMU, GCC 13 and Python — are pinned
# to their upstream version and not to Ubuntu's revision of it, which floats.
# Those are security-maintained, and an exact revision of one breaks the build
# two ways: the archive carries one revision at a time and withdraws the last,
# as it did QEMU's 0ubuntu1.18, and a package whose siblings are locked to its
# own version breaks as soon as they move, as gcc-13 did when cpp-13 and
# gcc-13-base went to ~24.04.2 while this asked for ~24.04.1. What a build here
# depends on is the compiler and the emulation, which a revision of the same
# upstream version does not change. The rest come from the base release, which
# does not move, so they stay exact.
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        gcc=4:13.2.0-7ubuntu1 \
        gcc-13=13.3.0-* \
        libc6-dev \
        gcc-arm-none-eabi=15:13.2.rel1-2 \
        binutils-arm-none-eabi=2.42-1ubuntu1+23 \
        libnewlib-arm-none-eabi=4.4.0.20231231-2 \
        cppcheck=2.13.0-2ubuntu3 \
        qemu-system-arm=1:8.2.2+ds-* \
        python3=3.12.3-* \
        python3-venv=3.12.3-* \
        ca-certificates \
        git \
    && rm -rf /var/lib/apt/lists/*

# requirements-dev.txt includes the schedule tool's requirements by relative path.
COPY requirements-dev.txt /tmp/requirements/
COPY zule/tools/schedule/requirements.txt /tmp/requirements/zule/tools/schedule/
RUN python3 -m venv /opt/venv \
    && /opt/venv/bin/python -m pip install --no-cache-dir -r /tmp/requirements/requirements-dev.txt \
    && rm -rf /tmp/requirements
ENV PATH="/opt/venv/bin:${PATH}"
