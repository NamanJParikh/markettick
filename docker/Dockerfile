# Linux development image: matches CI (Ubuntu 24.04, GCC 13, Clang 18).
# Used for building and testing on macOS. Not for reported benchmark numbers (see plan.md 7.1).
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        clang \
        clang-format \
        libclang-rt-18-dev \
        cmake \
        ninja-build \
        git \
        gdb \
        ca-certificates \
        python3 \
        python3-pandas \
        python3-matplotlib \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
CMD ["bash"]
