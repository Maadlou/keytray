# Security policy

## Report a vulnerability

If the [Security tab](https://github.com/Maadlou/keytray/security) shows **Report a vulnerability**, use that form. Otherwise, [open an issue](https://github.com/Maadlou/keytray/issues/new/choose) that says you found a security problem and asks for a private way to send it. Leave the details out of the issue.

Include the Keytray version or the commit you built, your macOS or Windows version, what an attacker needs and gains, and steps to reproduce with made-up data.

## Supported versions

Fixes go into the latest release and `main`.

## What Keytray protects

A way around one of these is worth reporting.

- `native/pad_rules.h` refuses VIA commands that can reset or erase the pad.
- Keytray backs up the pad before it first writes to it.
- An agent's changes wait for your yes unless you turn that off, and no MCP tool can say yes.
- Names, notes and web addresses from an agent are checked, and Keytray shows all of what a suggested key will do.
