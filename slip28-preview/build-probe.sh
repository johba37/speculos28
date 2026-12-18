#!/bin/sh
set -eu
cd "$(dirname "$0")"
arm-linux-gnueabihf-gcc -mthumb -Os -Wall -Wextra -Werror -fno-pie -no-pie \
  -ffreestanding -fno-stack-protector -nostdlib -static -Wl,--build-id=none \
  -DSPECULOS_SLIP28_PREVIEW -I../speculos/sdk -T probe.ld probe.c -o probe.elf
