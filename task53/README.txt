TASK 53 - TLS CERTIFICATE INFORMATION VIEWER
============================================

PROJECT LOCATION
-----------------
Task53/TLSCertificateViewer/

FILES
-----
config.h  - User-adjustable buffer sizes, timeout values, and HTTP settings.
main.c    - Complete WinHTTP and certificate implementation.
README.txt - Build and run instructions.

REQUIREMENTS
------------
- Windows 10 or Windows 11
- Microsoft C compiler (MSVC)
- Windows SDK
- Developer Command Prompt for Visual Studio
- Network access to the HTTPS server being checked

BUILD
-----
Open a Developer Command Prompt and move to this folder.

Run:
cl /nologo /W4 /std:c17 /TC main.c /Fe:task53_tls_viewer.exe /link winhttp.lib crypt32.lib

RUN
---
Run:
task53_tls_viewer.exe

Enter a hostname and port, for example:
example.com:443

The program requests the root resource using HTTPS, displays the certificate
subject, issuer, validity dates, and verification result, and then releases
its resources.

HOW VERIFICATION WORKS
----------------------
1. WinHTTP performs its normal TLS certificate verification during the HTTPS
   connection. This program does not ignore or disable certificate errors.
2. If the HTTPS request succeeds, the program retrieves the server certificate.
3. The program builds a Windows certificate chain and applies the SSL server
   policy using the hostname entered by the user.
4. A certificate is reported as valid only when the explicit chain and SSL
   policy check succeeds.

IMPORTANT NOTES
---------------
- Use hostname:port, such as example.com:443. Do not enter https:// or a path.
- This sample accepts DNS hostnames and IPv4-style host input. IPv6 literal
  input is not supported by its simple hostname:port parser.
- The certificate dates are printed in UTC.
- A certificate can be rejected by WinHTTP before its details can be retrieved.
  In that case, the program reports the connection failure and any TLS failure
  flags received by its callback. It does not bypass the failure.
- The additional CertGetCertificateChain call uses the default chain-building
  flags. WinHTTP's normal TLS validation remains the primary connection check.
- A successful TLS certificate check does not mean the website's HTTP page
  returned status 200. This program is focused on the TLS certificate.

COMMON TESTS
------------
1. Valid certificate:
   example.com:443

2. Hostname mismatch:
   Connect to a hostname whose certificate does not cover that hostname.
   The request should fail normal TLS verification.

3. Untrusted or expired certificate:
   Use a controlled test server with an expired or untrusted certificate.
   The request should fail normal TLS verification.

4. Unreachable port:
   Use a valid hostname with a port where no HTTPS service is listening.
   The connection should fail, and certificate details will not be available.

SAFETY
------
Never add WINHTTP_FLAG_IGNORE_CERT_CN_INVALID,
WINHTTP_FLAG_IGNORE_CERT_DATE_INVALID, or other flags that ignore certificate
errors. Do not disable certificate verification to make a test pass.
