# Security policy

## Supported versions
Only the latest release receives fixes.

## Reporting a vulnerability
Please do **not** open a public issue. Use GitHub's private reporting:
**Security tab > Report a vulnerability** on this repository.

Include the Antor version, Windows version, and steps to reproduce. You will get a reply within
7 days. Fixes are released as a new tagged version with a changelog entry.

## Verifying a download
Every release has `SHA256SUMS.txt`. In PowerShell:

    Get-FileHash .\Antor-Setup.exe -Algorithm SHA256

The result must match the line in `SHA256SUMS.txt`. Releases are built from public source by
GitHub Actions; see [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md).
