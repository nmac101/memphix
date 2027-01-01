/* Private namespaces: an alias in this process for a boundary (name and SIDs). */
#include "check.h"
#include <sddl.h>
typedef HANDLE (WINAPI *create_t)( SECURITY_ATTRIBUTES *, void *, const char * );
typedef HANDLE (WINAPI *open_t)( void *, const char * );

int main( int argc, char **argv )
{
    HANDLE in2, b1, b2, b3, n1, n2, n3, m, m2; PSID world, users;
    create_t createA = PROC( "kernel32", "CreatePrivateNamespaceA" );
    open_t openA = PROC( "kernel32", "OpenPrivateNamespaceA" );

    ConvertStringSidToSidA( "S-1-1-0", &world ); ConvertStringSidToSidA( "S-1-5-32-545", &users );
    b1 = CreateBoundaryDescriptorW( L"b1", 0 ); CHECK( AddSIDToBoundaryDescriptor( &b1, world ), "%lu", GetLastError() );
    if (argc > 1)  /* the other process: the same name and boundary */
    {
        m = OpenMutexW( SYNCHRONIZE, FALSE, L"ns\\m" ); CHECK( !m, "the first process's alias" );
        n1 = OpenPrivateNamespaceW( b1, L"ns" ); CHECK( n1 != 0, "%lu", GetLastError() );
        m = OpenMutexW( SYNCHRONIZE, FALSE, L"ns\\m" ); CHECK( m != 0, "%lu", GetLastError() );
        m2 = OpenFileMappingW( FILE_MAP_READ, FALSE, L"ns\\map" ); CHECK( m2 != 0, "%lu", GetLastError() );
        DONE( "namespace, second process" );
    }
    b2 = CreateBoundaryDescriptorW( L"b2", 0 ); AddSIDToBoundaryDescriptor( &b2, world );
    b3 = CreateBoundaryDescriptorW( L"b1", 0 ); AddSIDToBoundaryDescriptor( &b3, users );

    SetLastError( 0 ); n1 = CreatePrivateNamespaceW( NULL, b1, L"ns" ); CHECK( n1 != 0, "%lu", GetLastError() );
    n2 = CreatePrivateNamespaceW( NULL, b1, L"ns" );
    CHECK( !n2 && GetLastError() == ERROR_ALREADY_EXISTS, "%p %lu", n2, GetLastError() );
    n2 = OpenPrivateNamespaceW( b2, L"ns" );
    CHECK( !n2, "another name: %p %lu", n2, GetLastError() );
    n2 = OpenPrivateNamespaceW( b3, L"ns3" );
    CHECK( !n2, "another SID: %p %lu", n2, GetLastError() );
    n3 = CreatePrivateNamespaceW( NULL, b2, L"ns2" ); CHECK( n3 != 0, "%lu", GetLastError() );

    m = CreateMutexW( NULL, FALSE, L"ns\\m" ); CHECK( m && GetLastError() != ERROR_ALREADY_EXISTS, "%lu", GetLastError() );
    SetLastError( 0 ); m2 = CreateMutexW( NULL, FALSE, L"ns2\\m" ); CHECK( m2 && !GetLastError(), "%lu", GetLastError() ); in2 = m2;
    SetLastError( 0 ); m2 = CreateMutexA( NULL, FALSE, "ns\\m" ); CHECK( m2 && GetLastError() == ERROR_ALREADY_EXISTS, "%lu", GetLastError() );
    SetLastError( 0 ); m2 = CreateMutexA( NULL, FALSE, "Local\\m" ); CHECK( m2 && !GetLastError(), "%lu", GetLastError() );
    m2 = CreateFileMappingW( INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, L"ns\\map" ); CHECK( m2 != 0, "%lu", GetLastError() );
    m2 = CreateMutexW( NULL, FALSE, L"nowhere\\m" ); CHECK( !m2 && GetLastError() == ERROR_PATH_NOT_FOUND, "%lu", GetLastError() );
    {
        char cmd[MAX_PATH + 4]; STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi; DWORD code = 1;
        fflush( stdout ); sprintf( cmd, "%s x", argv[0] );
        if (CreateProcessA( NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi ))
        { WaitForSingleObject( pi.hProcess, 20000 ); GetExitCodeProcess( pi.hProcess, &code ); }
        CHECK( !code, "the second process" );
    }
    CloseHandle( in2 );
    CHECK( ClosePrivateNamespace( n3, PRIVATE_NAMESPACE_FLAG_DESTROY ), "%lu", GetLastError() );
    CHECK( !OpenMutexW( SYNCHRONIZE, FALSE, L"ns2\\m" ), "alias after close" );
    n3 = CreatePrivateNamespaceW( NULL, b2, L"ns2" ); CHECK( n3 != 0, "%lu", GetLastError() );

    CHECK( createA && openA, "no ANSI functions" );
    b1 = CreateBoundaryDescriptorA( "bA", 0 ); CHECK( b1 != 0, "%lu", GetLastError() );
    if (createA && openA && b1)
    {
        CHECK( AddSIDToBoundaryDescriptor( &b1, world ), "%lu", GetLastError() );
        n1 = createA( NULL, b1, "nsA" ); CHECK( n1 != 0, "%lu", GetLastError() );
        b2 = CreateBoundaryDescriptorW( L"bA", 0 ); AddSIDToBoundaryDescriptor( &b2, world );
        n2 = openA( b2, "nsA" ); CHECK( n2 != 0, "%lu", GetLastError() );
    }
    DONE( "namespace" );
}
