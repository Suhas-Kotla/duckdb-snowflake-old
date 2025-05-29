# JWT Authentication for Snowflake Extension

The Snowflake extension supports both password-based and JWT (key-pair) authentication, including support for encrypted private keys.

## Important: Account Identifier Format

When using the SQL API v2 with JWT authentication, you must provide the full account identifier:

- **With Region**: `YZ55889.us-east-1` (account locator + region)
- **Organization Format**: `myorg-myaccount` (preferred format)
- **Full URL**: `YZ55889.us-east-1.snowflakecomputing.com` (also accepted)

Just providing the account locator (e.g., `YZ55889`) without region will result in a 404 error.

## Using JWT Authentication

### Option 1: Inline PEM Key
You can pass the private key directly as a string:

```sql
-- Create connection with inline private key
SELECT create_snowflake_connection(
    'my_jwt_conn',
    'YZ55889.us-east-1',  -- Full account identifier with region
    'myuser',
    '-----BEGIN RSA PRIVATE KEY-----
MIIEowIBAAKCAQEA...
-----END RSA PRIVATE KEY-----'
);

-- Or using organization-account name format
SELECT create_snowflake_connection(
    'my_jwt_conn',
    'myorg-myaccount',  -- Organization-account name format
    'myuser',
    '-----BEGIN RSA PRIVATE KEY-----
MIIEowIBAAKCAQEA...
-----END RSA PRIVATE KEY-----'
);
```

### Option 2: PEM File Path
You can pass the path to a PEM file:

```sql
-- Create connection with private key file
SELECT create_snowflake_connection(
    'my_jwt_conn',
    'YZ55889.us-east-1',  -- Full account identifier with region
    'myuser',
    '/path/to/private_key.pem'
);
```

### With Optional Parameters
```sql
SELECT create_snowflake_connection(
    'my_jwt_conn',
    'YZ55889.us-east-1',  -- Full account identifier with region
    'myuser',
    '/path/to/private_key.pem',
    'MY_WAREHOUSE',    -- warehouse
    'MY_DATABASE',     -- database
    'MY_SCHEMA',       -- schema
    'MY_ROLE'          -- role
);
```

### Option 3: Encrypted Private Key
For encrypted private keys, use the dedicated JWT function:

```sql
-- Create connection with encrypted private key file
SELECT create_snowflake_jwt_connection(
    'my_jwt_conn',
    'YZ55889.us-east-1',  -- Full account identifier with region
    'myuser',
    '/path/to/encrypted_private_key.pem',
    'your_private_key_password'
);
```

## How It Works

The extension automatically detects JWT authentication when:
- The password parameter contains "-----BEGIN" (inline PEM key)
- The password parameter contains ".pem" (file path)

For regular password authentication, just pass the password as usual:

```sql
SELECT create_snowflake_connection(
    'my_pwd_conn',
    'YZ55889.us-east-1',  -- Full account identifier with region
    'myuser',
    'mypassword'
);
```

## Prerequisites for JWT Authentication

1. Generate an RSA key pair:
```bash
# Generate unencrypted private key
openssl genrsa -out snowflake_key.pem 2048

# Or generate encrypted private key (recommended)
openssl genrsa -aes256 -out snowflake_key_encrypted.pem 2048

# Generate public key
openssl rsa -in snowflake_key.pem -pubout -out snowflake_key.pub
```

2. Configure the public key in Snowflake:
```sql
-- In Snowflake
ALTER USER myuser SET RSA_PUBLIC_KEY='MIIBIjANBg...';
```

3. Use the private key (snowflake_key.pem) with the extension.