# Code signing policy

Free code signing provided by [SignPath.io](https://signpath.io), certificate by [SignPath Foundation](https://signpath.org).

## What is signed

Only the Windows installer `Antor-Setup.exe`, built from this repository's public source by the
GitHub Actions workflow in `.github/workflows/build.yml`. Nothing is signed from a developer PC.

## Team and roles

| Role | Who | Responsibility |
|---|---|---|
| Author, reviewer, approver | [FreakNgo](https://github.com/FreakNgo) | Writes and reviews the code, approves every signing request |

Every signing request is made from a tagged release (`vX.Y.Z`) and is approved manually in SignPath.
Multi-factor authentication is enabled on the GitHub and SignPath accounts of everyone with access.

## Build and release rules

- Signed files are built only by GitHub-hosted runners from the `main` branch, from a tag whose number matches `APP_VERSION` in `src/shared.h`.
- The source is public and MIT licensed. No proprietary components are included. The Microsoft WebView2 loader is a redistributable system component.
- Each release also publishes `SHA256SUMS.txt` so downloads can be verified.

## Privacy

See [PRIVACY.md](PRIVACY.md). The signing process does not add any data collection to the app.

## Reporting a problem

Report a suspected misuse of the certificate or a security problem through [SECURITY.md](SECURITY.md).
