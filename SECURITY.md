# Security Policy

## Scope

This project is a native C++ game engine reimplementation that parses local game data files (`.zpr`, `.f01`, `.sav`, `.lbm`/`.pcx`/`.gif`/`.flc`) and supports multiplayer networking (DirectPlay in v1.0; UDP/ENet planned in v2.0).

## Supported Versions

| Version | Supported |
|---|---|
| `v1.0.x` (`v1.0-parity`) | Critical crash & security fixes |
| `main` (`v2.0` development) | Active development |

## Reporting a Vulnerability

If you discover a security vulnerability (such as a remote code execution or memory corruption bug reachable over multiplayer packets or untrusted `.f01` fortress / map files):

1. **Please do NOT open a public issue with exploit details.**
2. Use GitHub's **Private Vulnerability Reporting** ("Security" tab -> "Report a vulnerability") on this repository, or contact the maintainer directly.
3. Include reproduction steps, the build version/commit hash, and any relevant `strat_re.log` crash output.

We will acknowledge reports as promptly as possible and coordinate a fix before public disclosure.
