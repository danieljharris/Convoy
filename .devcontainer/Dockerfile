# Convoy development image — Ubuntu 24.04, GCC 13 + Clang 18 (mirrors CI / danieljharris/cpp-devcontainer conventions).
FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive

USER root

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        clang-18 \
        cmake \
        curl \
        g++-13 \
        gcc-13 \
        git \
        jq \
        libstdc++-13-dev \
        libgcc-13-dev \
        libc6-dev \
        linux-libc-dev \
        ninja-build \
        nodejs \
        npm \
        pkg-config \
        sudo \
        tar \
        unzip \
        zip \
    && rm -rf /var/lib/apt/lists/* \
    && update-alternatives --install /usr/bin/clang clang /usr/bin/clang-18 100 \
    && update-alternatives --install /usr/bin/clang++ clang++ /usr/bin/clang++-18 100

# Clang wrappers (danieljharris/cpp-devcontainer): libstdc++ builds get __cpp_concepts.
COPY clang-wrap/clang-18 clang-wrap/clang++-18 /tmp/clang-wrap/
RUN set -eux; \
    upstream="$(readlink -f /usr/bin/clang-18)"; \
    cp -a "${upstream}" /usr/lib/llvm-18/bin/clang-18.wrapped; \
    cp -a "$(readlink -f /usr/bin/clang++-18)" /usr/lib/llvm-18/bin/clang++-18.wrapped; \
    install -m 0755 /tmp/clang-wrap/clang-18 /usr/bin/clang-18; \
    install -m 0755 /tmp/clang-wrap/clang++-18 /usr/bin/clang++-18; \
    rm -rf /tmp/clang-wrap; \
    test -x /usr/lib/llvm-18/bin/clang-18.wrapped

# vcpkg (overlay installs use VCPKG_ROOT + repo ports/)
RUN git clone --depth 1 https://github.com/microsoft/vcpkg.git /opt/vcpkg \
    && /opt/vcpkg/bootstrap-vcpkg.sh -disableMetrics

ENV VCPKG_ROOT=/opt/vcpkg \
    VCPKG_FORCE_SYSTEM_BINARIES=1 \
    CXX=g++-13 \
    CC=gcc-13

# Rust (system-wide so CI devcontainer runs work for any user)
ENV RUSTUP_HOME=/usr/local/rustup \
    CARGO_HOME=/usr/local/cargo
RUN curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs \
    | sh -s -- -y --default-toolchain stable --profile minimal --no-modify-path \
    && chmod -R a+rwX /usr/local/rustup /usr/local/cargo
ENV PATH="/usr/local/cargo/bin:${PATH}"
RUN rustup component add clippy rustfmt

ARG USERNAME=vscode
ARG USER_UID=1000
ARG USER_GID=$USER_UID

# Ubuntu 24.04 reserves UID/GID 1000 for the default `ubuntu` account.
RUN userdel -r ubuntu 2>/dev/null || true \
    && groupdel ubuntu 2>/dev/null || true \
    && groupadd --gid "${USER_GID}" "${USERNAME}" \
    && useradd --uid "${USER_UID}" --gid "${USER_GID}" -m -s /bin/bash "${USERNAME}" \
    && echo "${USERNAME} ALL=(ALL) NOPASSWD:ALL" > "/etc/sudoers.d/${USERNAME}" \
    && chmod 0440 "/etc/sudoers.d/${USERNAME}"

USER "${USERNAME}"
WORKDIR /home/${USERNAME}