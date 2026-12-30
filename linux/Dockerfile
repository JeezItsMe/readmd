# Build and test environment for ReadMD on Linux (the oldest Ubuntu we target).
# From the repo root:
#   docker build -t readmd-linux linux
#   docker run --rm -v "${PWD}:/src:ro" readmd-linux bash /src/linux/test.sh
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build pkg-config file dpkg-dev \
    libgtk-4-dev libsoup-3.0-dev libfontconfig-dev librsvg2-common appstream \
    xvfb xauth dbus-daemon fonts-dejavu-core fonts-noto-color-emoji
