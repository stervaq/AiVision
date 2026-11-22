#ifndef LICENSE_AUTH_H
#define LICENSE_AUTH_H

#include <string>

namespace LicenseAuth {

struct AuthResult {
    bool success = false;
    std::string message;
    std::string expiry;
    std::string key;
    std::string hwid;
};

// Returns machine unique hardware ID (always >= 20 chars)
std::string GetHWID();

// Validates a specific license key against KeyAuth servers
AuthResult ValidateKey(const std::string& key);

// Main entry point for license verification.
// Checks existing license.key; if missing/invalid, prompts user in console.
// Returns true if authenticated, false if aborted/failed.
bool VerifyLicense();

// Returns cached license information (for display in Web UI / About)
AuthResult GetCachedAuthInfo();

} // namespace LicenseAuth

#endif // LICENSE_AUTH_H
