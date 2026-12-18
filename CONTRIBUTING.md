# Contributing

Bug reports and pull requests are welcome.

1. Open an issue first for larger changes.
2. Build with `./build.sh` (MinGW-w64 and python3; cross-builds from Linux).
3. Keep changes small and focused. Do not add third-party code without a compatible licence.
4. To release: change `APP_VERSION` in `src/shared.h`, commit, tag the same number (`git tag vX.Y.Z`) and push the tag.
