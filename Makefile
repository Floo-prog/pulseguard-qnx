# PulseGuard - Linux host build + tests. QNX target: see qnx/build-qnx.sh
CC      ?= cc
CFLAGS  ?= -O2 -std=c11 -Wall -Wextra -Werror -Iinclude
BUILD   := build

all: $(BUILD)/pulseguard $(BUILD)/test_pulseguard

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/pulseguard: src/main.c src/pulseguard.c include/pulseguard.h | $(BUILD)
	$(CC) $(CFLAGS) src/main.c src/pulseguard.c -o $@

$(BUILD)/test_pulseguard: tests/test_pulseguard.c src/pulseguard.c include/pulseguard.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_pulseguard.c src/pulseguard.c -o $@

# Syntax-check the QNX-only sources on Linux against minimal stubs.
# This catches typos in CI; it is NOT a substitute for the qcc build.
qnx-syntax:
	$(CC) -std=c11 -Wall -Wextra -D__QNXNTO__ -Itests/qnx_stubs -Iinclude \
	    -fsyntax-only src/qnx_server.c src/qnx_client.c
	@echo "qnx-syntax OK (stub headers; real build needs QNX SDP 8.0 qcc)"

test: all qnx-syntax
	./$(BUILD)/test_pulseguard
	./$(BUILD)/pulseguard --scenario normal --beats 200 --quiet
	./$(BUILD)/pulseguard --scenario mixed --beats 120 \
	    --json $(BUILD)/report.json --csv $(BUILD)/report.csv
	python3 tools/analyze.py $(BUILD)/report.json
	python3 -m py_compile tools/analyze.py tests/test_analyze.py
	python3 tests/test_analyze.py

demo: $(BUILD)/pulseguard
	./$(BUILD)/pulseguard --scenario mixed --beats 120 \
	    --json $(BUILD)/report.json --csv $(BUILD)/report.csv

clean:
	rm -rf $(BUILD) __pycache__ tools/__pycache__ tests/__pycache__

.PHONY: all test demo clean qnx-syntax
