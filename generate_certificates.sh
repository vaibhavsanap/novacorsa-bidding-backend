#!/bin/bash

# Generate self-signed SSL certificates for the bidding backend
# These certificates are used for HTTPS connections

echo "Generating SSL certificates for NovaCorsa Bidding Backend..."

# Generate private key
openssl genrsa -out key.pem 2048

# Generate certificate signing request and self-signed certificate
openssl req -new -x509 -key key.pem -out cert.pem -days 365 -subj "/CN=localhost"

echo "Certificates generated successfully!"
echo "  - cert.pem: Certificate file"
echo "  - key.pem: Private key file"
echo ""
echo "Note: These are self-signed certificates for development/testing purposes."
echo "For production, use certificates from a trusted Certificate Authority."

