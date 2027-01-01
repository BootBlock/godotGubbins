#!/usr/bin/env python3
"""Check the pitwall program with a client that nobody here wrote: the public Python SDK of the Model Context Protocol
(`pip install mcp==2.4.1`), in both eras of the protocol.

The regression it catches: a message that agrees with this project's own reading of the specification, but that a real
client refuses. No engine runs: tools/pitwall_check.py has the games.

Usage: pitwall_sdk_check.py --pitwall <program> [--project <folder>]
It exits with 0 when every check passed.
"""

from __future__ import annotations

import argparse
import asyncio
import sys
from pathlib import Path

from mcp.client.client import Client
from mcp.client.stdio import StdioServerParameters

ROOT = Path(__file__).resolve().parents[1]
# How the SDK agrees on a version: by the new revision's own request, and by the old handshake.
MODES = {"auto": "2026-07-28", "legacy": "2025-11-25"}


async def check(mode: str, version: str, server: StdioServerParameters) -> list[str]:
    """What is wrong in this mode."""
    faults = []

    def expect(condition: bool, what: str, seen: object) -> None:
        if not condition:
            faults.append(f"{mode}: {what}. Seen: {seen}")

    async with Client(server, mode=mode, read_timeout_seconds=30) as client:
        expect(client.protocol_version == version, f"the two agree on {version}", client.protocol_version)
        tools = (await client.list_tools()).tools
        expect([tool.name for tool in tools] == ["session", "inspect", "logs", "watch", "performance", "figures", "input", "guide"], "the client lists the tools", tools)
        status = await client.call_tool("session", {"action": "status"})
        expect(not status.is_error and "with a Pitwall link" in status.content[0].text, "a call is answered", status)
        refused = await client.call_tool("logs", {"game": "none-0000"})
        expect(refused.is_error and refused.content[0].text.startswith("no_game: "), "a refusal is the tool's error", refused)
    return faults


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--pitwall", required=True)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    options = parser.parse_args(argv)
    server = StdioServerParameters(command=str(Path(options.pitwall).resolve()), args=["--project", str(options.project.resolve())])
    faults = [fault for mode, version in MODES.items() for fault in asyncio.run(check(mode, version, server))]
    print("\n".join(faults) or f"The public client lists and calls the tools in {len(MODES)} eras.")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
