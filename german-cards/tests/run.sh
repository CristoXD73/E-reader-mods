#!/bin/bash
cd "$(dirname "$0")" && exec /System/Library/Frameworks/JavaScriptCore.framework/Versions/Current/Helpers/jsc -m rules.mjs
