# Security Policy

## Supported versions

ac-srv-manager is in early development. Only the latest release (or `main` before the first release)
receives security fixes.

## Reporting a vulnerability

**Please do not report security vulnerabilities in public issues.**

Report them privately through GitHub's
[private vulnerability reporting](https://github.com/itsmrma/ac-srv-manager/security/advisories/new)
("Report a vulnerability" on the repository's **Security** tab). Include:

- a description of the issue and its impact,
- steps to reproduce or a proof of concept,
- the affected version or commit, and your Windows version.

You can expect an acknowledgement within 7 days. We'll keep you informed while we investigate and
credit you in the advisory unless you prefer to stay anonymous.

## Scope

In scope:

- the ac-srv-manager application and its handling of files, presets, imported configurations
  and Content Manager presets;
- the local process supervision of `acServer.exe` and the **UDP Plugin Relay** / HTTP polling code;
- exported **Server Packages** and the scripts they contain.

Out of scope: vulnerabilities in Kunos `acServer.exe` itself, in Assetto Corsa, Content Manager,
Custom Shaders Patch or third-party UDP plugins. Please report those to their maintainers.
