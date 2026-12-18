FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive
RUN sed -i -e '/^deb /!d' -e '/backports/d' -e 's/main restricted.*/main/' -e '/ multiverse/d' /etc/apt/sources.list && apt-get -o Acquire::Retries=3 update && apt-get install -y --no-install-recommends cmake ninja-build clang-15 lld-15 libstdc++-12-dev libsdl2-dev libssl-dev patchelf squashfs-tools pkg-config zstd xz-utils
