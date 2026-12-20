#!/usr/bin/env python3
"""Kept for the old command line: the pack is now built by tools/asset_pipeline/build.py."""
import os
import runpy

runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "asset_pipeline", "build.py"), run_name="__main__")
