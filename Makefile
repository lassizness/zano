# Copyright (c) 2014-2019 Zano Project
# Copyright (c) 2014 The Cryptonote developers
# Distributed under the MIT/X11 software license; see LICENSE.

.PHONY: all build prepare test
all:
	bash utils/fork/build-local.sh all
build:
	bash utils/fork/build-local.sh build
prepare:
	bash utils/fork/build-local.sh prepare
test:
	bash utils/fork/build-local.sh test
