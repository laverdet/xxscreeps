FROM debian:sid
ARG LLVM_VERSION
RUN <<DONE
	set -eux

	# redis >=8.2 or whatever
	apt update
	apt install -y curl gpg
	curl -fsSL https://packages.redis.io/keys/deb | gpg --dearmor --yes -o /usr/share/keyrings/redis-archive-keyring.gpg
	chmod 644 /usr/share/keyrings/redis-archive-keyring.gpg
	echo "deb [signed-by=/usr/share/keyrings/redis-archive-keyring.gpg] https://packages.redis.io/deb trixie main" > /etc/apt/sources.list.d/redis.list

	# Prerequisites & tools. Mostly for the pathfinder build.
	apt update
	apt install -y \
		build-essential \
		clang-$LLVM_VERSION \
		clang-format-$LLVM_VERSION \
		clang-tidy-$LLVM_VERSION \
		clangd-$LLVM_VERSION \
		cmake \
		curl \
		entr \
		git \
		jq \
		libboost-all-dev \
		libglib2.0-dev \
		lld-$LLVM_VERSION \
		lldb-$LLVM_VERSION \
		locales-all \
		man \
		ninja-build \
		pkg-config \
		python3 \
		redis \
		vim \
		yq \
	;

	# Symlink clang binaries
	for name in /usr/bin/clang*-$LLVM_VERSION; do ln -s "$name" "${name%-$LLVM_VERSION}"; done
	for name in /usr/bin/llvm-$LLVM_VERSION; do ln -s "$name" "${name%-$LLVM_VERSION}"; done
DONE
EXPOSE 21025/tcp
