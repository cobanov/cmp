FROM debian:13-slim
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends gcc libc6-dev make pkg-config libsdl2-dev libsdl2-ttf-dev libmpv2 fonts-dejavu-core ffmpeg python3 && cd /tmp && apt-get download libmpv-dev && dpkg-deb -x libmpv-dev*.deb / && rm -rf /var/lib/apt/lists/*
WORKDIR /src
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends libsdl2-image-dev clang-format && rm -rf /var/lib/apt/lists/*
RUN apt-get update && apt-get install -y --no-install-recommends g++ && rm -rf /var/lib/apt/lists/*
RUN apt-get update && apt-get install -y --no-install-recommends libavformat-dev && rm -rf /var/lib/apt/lists/*
