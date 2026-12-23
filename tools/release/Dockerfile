# What package_in_docker.sh builds the Linux package in: Ubuntu 20.04 (glibc 2.31), so the library runs on that and
# anything newer, with a compiler that knows C++23.
FROM ubuntu:20.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && \
    apt-get install -y --no-install-recommends binutils ca-certificates git python3-pip software-properties-common && \
    add-apt-repository -y ppa:ubuntu-toolchain-r/test && \
    apt-get install -y --no-install-recommends g++-13 && \
    pip3 install --no-cache-dir cmake ninja && \
    rm -rf /var/lib/apt/lists/*
ENV CC=gcc-13 CXX=g++-13 HOME=/tmp
