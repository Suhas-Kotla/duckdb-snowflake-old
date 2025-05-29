#!/bin/bash
set -e

echo "Setting up basic development environment..."

# Detect OS
if [[ "$OSTYPE" == "linux-gnu"* ]]; then
    if command -v apt-get &> /dev/null; then
        echo "Installing dependencies on Debian/Ubuntu..."
        sudo apt-get update
        sudo apt-get install -y cmake build-essential git
    elif command -v yum &> /dev/null; then
        echo "Installing dependencies on RHEL/CentOS..."
        sudo yum install -y cmake gcc-c++ git
    else
        echo "Unsupported Linux distribution"
        exit 1
    fi
elif [[ "$OSTYPE" == "darwin"* ]]; then
    echo "Installing dependencies on macOS..."
    if ! command -v brew &> /dev/null; then
        echo "Homebrew not found. Please install Homebrew first."
        exit 1
    fi
    brew install cmake
else
    echo "Unsupported OS: $OSTYPE"
    exit 1
fi

echo "Basic development environment setup complete!"
echo ""
echo "Next steps:"
echo "1. Run 'make' to build the extension"
echo "2. Run 'make test' to run tests"
echo "3. For full Snowflake SDK support, run './scripts/setup_snowflake_deps.sh'"