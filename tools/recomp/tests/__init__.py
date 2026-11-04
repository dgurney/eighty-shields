"""Resolve native tester modules before any caller can import their sources."""

from .accelerate import install

install()
