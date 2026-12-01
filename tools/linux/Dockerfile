# Build environment for the Linux build of the game core / dedicated server.
# Debian 12 ships GCC 12; Jolt Physics requires GCC 12 or newer.
FROM debian:12

RUN apt-get update \
 && apt-get install -y --no-install-recommends g++ cmake ninja-build git ca-certificates \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /build
