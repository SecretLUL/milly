# Bau-Umgebung für den Linux-Build des Spielkerns (später: des Servers fürs NAS).
# Debian 12 bringt GCC 12 mit; Jolt Physics braucht GCC 12 oder neuer (PLAN.md, Anhang B).
FROM debian:12

RUN apt-get update \
 && apt-get install -y --no-install-recommends g++ cmake ninja-build git ca-certificates \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /bau
