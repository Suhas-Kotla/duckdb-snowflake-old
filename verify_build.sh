#!/bin/bash

echo "Verifying extension build..."

# Check if the extension file exists
if [ -f "build/snowflake_extension.duckdb_extension" ]; then
    echo "✓ Extension file exists"
    echo "  Size: $(ls -lh build/snowflake_extension.duckdb_extension | awk '{print $5}')"
    echo "  Type: $(file -b build/snowflake_extension.duckdb_extension)"
else
    echo "✗ Extension file not found"
    exit 1
fi

# Check symbols in the extension
echo -e "\nChecking exported symbols..."
nm -D build/snowflake_extension.duckdb_extension | grep -E "(hello_world|greet|snowflake_init)" | head -10

echo -e "\nBuild verification complete!"