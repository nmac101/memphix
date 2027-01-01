/* Secure pages in programs of XP's time: the protocol that is offered, and the check of certificates.
 *
 * i686-w64-mingw32-gcc -o old-https.exe old-https.c -lsecur32 -lcrypt32 -lwintrust -ladvapi32 */
#define SECURITY_WIN32
#include <windows.h>
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <security.h>
#include <schannel.h>
#include <stdio.h>

#ifndef SECURITY_FLAG_IGNORE_UNKNOWN_CA
#define SECURITY_FLAG_IGNORE_UNKNOWN_CA 0x100
#endif

static int failed;

static void check(const char *what, DWORD got, DWORD expected)
{
    printf("%s: %s (%08lx)\n", got == expected ? "ok" : "FAILED", what, got);
    if (got != expected) failed = 1;
}

/* The version in the first message to the server. */
static DWORD offered(DWORD protocols)
{
    SCHANNEL_CRED want = {SCHANNEL_CRED_VERSION};
    SecBuffer buffer = {0, SECBUFFER_TOKEN, NULL};
    SecBufferDesc out = {SECBUFFER_VERSION, 1, &buffer};
    CredHandle credentials;
    CtxtHandle context;
    DWORD flags, version = 0;

    want.grbitEnabledProtocols = protocols;
    if (AcquireCredentialsHandleA(NULL, (char *)UNISP_NAME_A, SECPKG_CRED_OUTBOUND, NULL, &want, NULL, NULL, &credentials, NULL)) return 0;
    if (InitializeSecurityContextA(&credentials, NULL, (char *)"localhost", ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM, 0, 0, NULL, 0,
                                   &context, &out, &flags, NULL) == SEC_I_CONTINUE_NEEDED && buffer.cbBuffer > 10)
        version = ((BYTE *)buffer.pvBuffer)[9] << 8 | ((BYTE *)buffer.pvBuffer)[10];
    return version;
}

static DWORD verify(const CERT_CONTEXT *certificate, const WCHAR *server, DWORD ignore)
{
    GUID action = HTTPSPROV_ACTION;
    HTTPSPolicyCallbackData https = {{sizeof(https)}, AUTHTYPE_SERVER, ignore, (WCHAR *)server};
    WINTRUST_CERT_INFO info = {sizeof(info), L"test", (CERT_CONTEXT *)certificate};
    WINTRUST_DATA data = {sizeof(data), &https};

    data.dwUIChoice = WTD_UI_NONE;
    data.dwUnionChoice = WTD_CHOICE_CERT;
    data.pCert = &info;
    return WinVerifyTrust(NULL, &action, &data);
}

int main(void)
{
    BYTE name[64];
    CERT_NAME_BLOB subject = {sizeof(name), name};
    const CERT_CONTEXT *certificate;

    check("SSL 3 alone offers TLS 1.2", offered(SP_PROT_SSL3_CLIENT), 0x0303);
    check("SSL 2 and 3 offer TLS 1.2", offered(SP_PROT_SSL2_CLIENT | SP_PROT_SSL3_CLIENT), 0x0303);
    check("TLS 1.1 stays TLS 1.1", offered(SP_PROT_TLS1_1_CLIENT), 0x0302);

    CertStrToNameW(X509_ASN_ENCODING, L"CN=localhost", CERT_X500_NAME_STR, NULL, name, &subject.cbData, NULL);
    certificate = CertCreateSelfSignCertificate(0, &subject, 0, NULL, NULL, NULL, NULL, NULL);
    if (!certificate) { printf("FAILED: no certificate (%lu)\n", GetLastError()); return 1; }
    check("an unknown authority is refused", verify(certificate, L"localhost", 0), CERT_E_UNTRUSTEDROOT);
    check("and taken if the program says so", verify(certificate, L"localhost", SECURITY_FLAG_IGNORE_UNKNOWN_CA), 0);
    check("a wrong name is refused", verify(certificate, L"elsewhere", SECURITY_FLAG_IGNORE_UNKNOWN_CA), CERT_E_CN_NO_MATCH);
    return failed;
}
