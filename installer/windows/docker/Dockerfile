FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        binutils-mingw-w64-x86-64 \
        build-essential \
        ca-certificates \
        curl \
        gcc-mingw-w64-x86-64 \
        make \
        xz-utils \
    && rm -rf /var/lib/apt/lists/*

COPY build-x64.sh /usr/local/bin/vitte-build-x64
RUN chmod 0755 /usr/local/bin/vitte-build-x64

ENTRYPOINT ["/usr/local/bin/vitte-build-x64"]
