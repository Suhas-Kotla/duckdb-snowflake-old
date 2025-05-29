# Development Setup for Snowflake DuckDB Extension

## Quick Start (Development Mode)

For initial development, we'll use a mock Snowflake connection to avoid the complexity of building libsnowflakeclient immediately.

### 1. Install System Dependencies

**Ubuntu/Debian:**
```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake libssl-dev libcurl4-openssl-dev
```

**macOS:**
```bash
brew install cmake openssl curl
```

### 2. Build the Extension

```bash
# Initialize DuckDB submodule
git submodule init
git submodule update

# Build extension
make
```

## Full Setup (With Snowflake SDK)

### Option 1: Using the Setup Script

```bash
# Run the automated setup script
./scripts/setup_snowflake_deps.sh

# Build with Snowflake support
make SNOWFLAKE_ENABLED=1
```

### Option 2: Manual Setup

1. **Install Dependencies via vcpkg (Recommended)**
   ```bash
   # DuckDB's build system handles vcpkg automatically
   # Just ensure vcpkg.json has the required dependencies
   ```

2. **Build libsnowflakeclient Manually**
   ```bash
   cd deps
   git clone https://github.com/snowflakedb/libsnowflakeclient.git
   cd libsnowflakeclient
   mkdir build && cd build
   cmake .. -DBUILD_SHARED_LIBS=OFF -DENABLE_ARROW=ON
   make -j$(nproc)
   ```

## Development Workflow

### 1. Start with Mock Implementation

Begin development using the mock Snowflake connection in `src/snowflake_mock.cpp`. This allows:
- Testing the DuckDB extension interface
- Developing the table function structure
- Implementing type mapping
- Testing without Snowflake credentials

### 2. Transition to Real Implementation

Once the extension structure is working:
1. Set up the real Snowflake SDK
2. Replace mock calls with actual Snowflake API calls
3. Test with a real Snowflake account

### 3. Testing

```bash
# Run tests
make test

# Test manually
./build/release/duckdb
LOAD 'build/release/extension/hello/hello.duckdb_extension';
SELECT * FROM snowflake_scan('mock://connection', 'test_table');
```

## Troubleshooting

### CMake Can't Find Snowflake SDK
- Ensure you've run the setup script
- Check that `deps/snowflake` exists
- Set `SNOWFLAKE_ROOT` environment variable

### Link Errors
- Verify all dependencies are installed
- Check that you're linking statically (`BUILD_SHARED_LIBS=OFF`)
- Ensure OpenSSL and cURL are available

### Runtime Errors
- Check Snowflake credentials are correct
- Verify network connectivity
- Enable debug logging