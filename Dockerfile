# Use an official Ubuntu as a parent image
FROM ubuntu:24.04

# Avoid interactive prompts during package installation
ENV DEBIAN_FRONTEND=noninteractive

# Install build dependencies
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    libboost-all-dev \
    libssl-dev \
    openssl \
    git \
    pkg-config \
    wget \
    && rm -rf /var/lib/apt/lists/*

# Install Custom MongoDB C Driver (Required for C++ Driver)
RUN wget https://github.com/mongodb/mongo-c-driver/releases/download/2.2.0/mongo-c-driver-2.2.0.tar.gz && \
    tar xzf mongo-c-driver-2.2.0.tar.gz && \
    cd mongo-c-driver-2.2.0 && \
    mkdir -p cmake_build && cd cmake_build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DENABLE_AUTOMATIC_INIT_AND_CLEANUP=OFF && \
    make -j$(nproc) && make install && \
    ldconfig && \
    cd ../.. && rm -rf mongo-c-driver-2.2.0 mongo-c-driver-2.2.0.tar.gz

# Install Custom MongoDB C++ Driver
RUN wget https://github.com/mongodb/mongo-cxx-driver/releases/download/r3.10.0/mongo-cxx-driver-r3.10.0.tar.gz && \
    tar xzf mongo-cxx-driver-r3.10.0.tar.gz && \
    cd mongo-cxx-driver-r3.10.0 && \
    mkdir -p cmake_build && cd cmake_build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_CXX_STANDARD=17 && \
    make -j$(nproc) && \
    make install && \
    ldconfig && \
    cd ../.. && rm -rf mongo-cxx-driver-r3.10.0 mongo-cxx-driver-r3.10.0.tar.gz

# Ensure /usr/local/lib is in library path
ENV LD_LIBRARY_PATH=/usr/local/lib:$LD_LIBRARY_PATH

# Set the working directory
WORKDIR /app

# Copy the current directory contents into the container
COPY . /app

# Create a build directory
WORKDIR /app/build

# Generate SSL certificates if they don't exist
RUN if [ ! -f ../cert.pem ] || [ ! -f ../key.pem ]; then \
    openssl genrsa -out ../key.pem 2048 && \
    openssl req -new -x509 -key ../key.pem -out ../cert.pem -days 365 -subj "/CN=localhost"; \
    fi

# configure and build
RUN cmake .. && make && cp ../cert.pem . && cp ../key.pem . && cp ../config.json .

# Expose port 8081
EXPOSE 8081

# Run the server
CMD ["./novacorsa_bidding_backend"]

