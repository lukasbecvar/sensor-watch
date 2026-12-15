# sensor-watch compiler fedora image
FROM fedora:latest

# install necessary packages
RUN dnf install -y \
    gcc-c++ \
    cmake \
    ninja-build \
    pkg-config \
    git \
    ca-certificates \
    file \
    rpm-build \
    SDL3-devel \
    dbus-devel \
    libX11-devel \
    libXext-devel \
    libXcursor-devel \
    libXi-devel \
    libXrandr-devel \
    libXScrnSaver-devel \
    libXfixes-devel \
    wayland-devel \
    libxkbcommon-devel \
    libdecor-devel \
    libdrm-devel \
    mesa-libgbm-devel \
    mesa-libEGL-devel \
    mesa-libGL-devel \
    mesa-libGLES-devel \
    && dnf clean all

# set working directory
WORKDIR /work
