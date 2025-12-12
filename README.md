# NovaCorsa Bidding Backend

Backend service for managing car bidding entries. This service handles the creation of car bidding entries and provides image upload URLs that point to the main NovaCorsa backend.

## Features

- **Create Car Bidding Entry**: POST endpoint to create a new car bidding entry
- **MongoDB Integration**: Stores bidding data in the same MongoDB instance as the main backend
- **Image Upload URL**: Returns a URL pointing to the main backend's image upload endpoint

## API Endpoints

### GET /api/bidding/cars

Fetches all car bidding entries with pagination support.

**Query Parameters:**
- `page` (optional): Page number, starts from 1 (default: 1)
- `limit` (optional): Number of items per page, max 100 (default: 10)
- `status` (optional): Filter by status - "active", "closed", or "pending"

**Example Request:**
```
GET /api/bidding/cars?page=1&limit=10&status=active
```

**Response (200 OK):**
```json
{
  "data": [
    {
      "id": "507f1f77bcf86cd799439011",
      "make": "Toyota",
      "model": "Camry",
      "expected_price": 25000.00,
      "kilometers_driven": 50000,
      "ownership_details": "First Owner",
      "location": "Mumbai, India",
      "folder_id": "507f1f77bcf86cd799439012",
      "created_at": "2024-01-01T12:00:00Z",
      "status": "active"
    }
  ],
  "meta": {
    "page": 1,
    "limit": 10,
    "total": 25,
    "total_pages": 3
  }
}
```

**Notes:**
- Results are sorted by `created_at` in descending order (newest first)
- If no `status` parameter is provided, all bidding entries are returned
- Empty `data` array is returned if no entries match the criteria

### POST /api/bidding/cars

Creates a new car bidding entry.

**Request Body:**
```json
{
  "make": "Toyota",
  "model": "Camry",
  "expected_price": 25000.00,
  "kilometers_driven": 50000,
  "ownership_details": "First Owner",
  "location": "Mumbai, India"
}
```

**Response (201 Created):**
```json
{
  "bidding_id": "507f1f77bcf86cd799439011",
  "folder_id": "507f1f77bcf86cd799439012",
  "image_upload_url": "https://localhost:8080/api/images/507f1f77bcf86cd799439012",
  "bidding": {
    "id": "507f1f77bcf86cd799439011",
    "make": "Toyota",
    "model": "Camry",
    "expected_price": 25000.00,
    "kilometers_driven": 50000,
    "ownership_details": "First Owner",
    "location": "Mumbai, India",
    "folder_id": "507f1f77bcf86cd799439012",
    "created_at": "2024-01-01T12:00:00Z",
    "status": "active"
  }
}
```

**Error Response (400 Bad Request):**
```json
{
  "error": "Missing required field: make"
}
```

### GET /health

Health check endpoint.

**Response:**
```json
{
  "status": "ok",
  "service": "novacorsa_bidding_backend"
}
```

## Configuration

Configuration is done via `config.json` or environment variables:

- `mongo_uri`: MongoDB connection URI (default: `mongodb://localhost:27017`)
- `main_backend_url`: URL of the main backend for image uploads (default: `https://localhost:8080`)

Environment variables override `config.json`:
- `MONGO_URI`: MongoDB connection URI
- `MAIN_BACKEND_URL`: Main backend URL

## Building

```bash
mkdir build
cd build
cmake ..
make
```

## SSL Certificates

Before running the server, you need to generate SSL certificates. You can use the provided script:

```bash
./generate_certificates.sh
```

Or generate them manually:

```bash
openssl genrsa -out key.pem 2048
openssl req -new -x509 -key key.pem -out cert.pem -days 365 -subj "/CN=localhost"
```

**Note:** These are self-signed certificates for development. For production, use certificates from a trusted CA.

## Running

Ensure you have:
1. MongoDB running
2. SSL certificates (`cert.pem` and `key.pem`) in the project root
3. `config.json` configured

```bash
# Copy certificates to build directory if building locally
cp cert.pem build/
cp key.pem build/
cp config.json build/

cd build
./novacorsa_bidding_backend
```

## Docker

Build and run with Docker Compose:

```bash
docker-compose up novacorsa-bidding-backend
```

## Postman Collection

A Postman collection is available for testing the API endpoints:

- **File**: `novacorsa_bidding.postman_collection.json`
- **Import**: Import this file into Postman to get pre-configured requests for all endpoints
- **Variables**: The collection includes variables for `baseUrl` (default: `https://localhost:8081`) and `mainBackendUrl` (default: `https://localhost:8080`)

The collection includes:
- Health check endpoints
- Create car bidding entry examples (Toyota, Honda, BMW, Maruti)
- Error case examples (missing fields, invalid data)
- Image upload workflow using the main backend's TUS protocol

**Note**: When creating a car bidding entry, the response includes `bidding_id`, `folder_id`, and `image_upload_url`. The collection automatically saves `bidding_id` and `folder_id` as variables for use in subsequent requests.

## Database Schema

Bidding entries are stored in MongoDB in the `novacorsa` database, `car_biddings` collection:

```json
{
  "_id": ObjectId("..."),
  "make": "Toyota",
  "model": "Camry",
  "expected_price": 25000.00,
  "kilometers_driven": 50000,
  "ownership_details": "First Owner",
  "location": "Mumbai, India",
  "folder_id": "507f1f77bcf86cd799439012",
  "created_at": "2024-01-01T12:00:00Z",
  "status": "active"
}
```

## Image Upload Workflow

1. Create a bidding entry via `POST /api/bidding/cars`
2. Receive `image_upload_url` in the response
3. Use the returned URL to upload images via the main backend's TUS protocol endpoint
4. Images are stored on the filesystem through the main backend service

## Architecture

- Uses Boost.Beast for HTTP/HTTPS server
- MongoDB C++ driver for database operations
- Follows the same architectural patterns as the main NovaCorsa backend
- Runs on port 8081 (main backend runs on 8080)

