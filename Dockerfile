FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    gcc \
    make \
    libc6-dev \
    linux-libc-dev \
    libcjson-dev \
    libpaho-mqtt-dev \
    can-utils \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY include/ include/
COPY src/ src/
COPY config/ config/
COPY Makefile .

RUN make all
