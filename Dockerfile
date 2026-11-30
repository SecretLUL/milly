FROM debian:bookworm AS builder

RUN apt-get update \
 && apt-get install -y --no-install-recommends g++ cmake ninja-build git ca-certificates \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . /src

RUN cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_NUR_KERN=ON \
 && cmake --build /build --target milly_server

FROM debian:bookworm-slim

LABEL org.opencontainers.image.source="https://github.com/SecretLUL/milly" \
      org.opencontainers.image.url="https://milly.ammarnashar.dev" \
      org.opencontainers.image.title="Milly Dedicated Server" \
      org.opencontainers.image.description="Dedizierter Koop-Server fuer den nativen C++20-Shooter Milly" \
      org.opencontainers.image.licenses="GPL-3.0-or-later"

RUN groupadd -g 1000 milly \
 && useradd -m -u 1000 -g 1000 -s /usr/sbin/nologin milly \
 && mkdir -p /app/daten /app/werte \
 && chown -R 1000:1000 /app

WORKDIR /app

COPY --from=builder /build/bin/milly_server /app/milly_server
COPY --from=builder /src/config /app/werte
COPY server/docker-entrypoint.sh /app/docker-entrypoint.sh

RUN sed -i 's/\r$//' /app/docker-entrypoint.sh \
 && chmod +x /app/milly_server /app/docker-entrypoint.sh \
 && chown -R 1000:1000 /app

USER 1000:1000

EXPOSE 27015/udp 8770/tcp

ENTRYPOINT ["/app/docker-entrypoint.sh"]
