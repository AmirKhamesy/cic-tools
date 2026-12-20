FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    gcc-sh4-linux-gnu binutils-sh4-linux-gnu make python3 file \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /work
