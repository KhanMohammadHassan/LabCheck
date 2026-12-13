
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
ENV TERM=xterm-256color
ENV HOME=/home/student

# Install LabCheck build and runtime dependencies.
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    libncurses-dev \
    vim \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# Create an unprivileged student account.
RUN useradd --create-home --uid 10001 --shell /bin/bash student

WORKDIR /opt/labcheck

# Copy only application files.
COPY Makefile ./
COPY include/ ./include/
COPY src/ ./src/
COPY data/ ./data/

# Compile and make the application files read-only.
RUN make headers-check && make all \
    && mkdir -p user_data \
    && chown -R root:root /opt/labcheck \
    && chmod -R a-w /opt/labcheck \
    && chmod 755 /opt/labcheck/user_data \
    && chown student:student /opt/labcheck/user_data \
    && chmod 700 /opt/labcheck/user_data \
    && chown student:student /home/student

USER student

ENTRYPOINT ["/opt/labcheck/build/labcheck"]
