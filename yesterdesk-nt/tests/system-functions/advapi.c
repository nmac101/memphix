/* Where access entries come from, and what a list gives. */
#include "check.h"
#include <aclapi.h>
#include <sddl.h>

static GENERIC_MAPPING map = { FILE_GENERIC_READ, FILE_GENERIC_WRITE, FILE_GENERIC_EXECUTE, FILE_ALL_ACCESS };

static ACL *dacl( const char *sddl )
{
    SECURITY_DESCRIPTOR *sd; ACL *acl; BOOL present, def;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorA( sddl, 1, (void **)&sd, NULL )) return NULL;
    GetSecurityDescriptorDacl( sd, &present, &acl, &def );
    return acl;
}

static void source(void)
{
    WCHAR tmp[MAX_PATH], dir[MAX_PATH], sub[MAX_PATH], file[MAX_PATH];
    INHERITED_FROMW from[4]; ACL *acl; DWORD err; HANDLE h;

    GetTempPathW( MAX_PATH, tmp );
    swprintf( dir, MAX_PATH, L"%lssrctest", tmp ); CreateDirectoryW( dir, NULL );
    swprintf( sub, MAX_PATH, L"%ls\\sub", dir ); CreateDirectoryW( sub, NULL );
    swprintf( file, MAX_PATH, L"%ls\\f", dir );
    h = CreateFileW( file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL ); CloseHandle( h );
    /* the folder: one entry for folders, one for files only, one for both */
    acl = dacl( "D:P(A;OICI;FA;;;WD)(A;CI;FR;;;BU)(A;OIIO;FX;;;BG)" );
    err = SetNamedSecurityInfoW( dir, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, NULL, NULL, acl, NULL );
    CHECK( !err, "%lu", err );

    acl = dacl( "D:(A;;FR;;;SY)(A;OICIID;FA;;;WD)(A;CIID;FR;;;BU)(A;OIIOID;FX;;;BG)" );
    err = GetInheritanceSourceW( sub, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, TRUE, NULL, 0, acl, NULL, &map, from );
    CHECK( !err, "%lu", err );
    CHECK( from[0].GenerationGap == 0 && !from[0].AncestorName, "%ld", from[0].GenerationGap );
    CHECK( from[1].GenerationGap == 1, "%ld", from[1].GenerationGap );
    CHECK( from[2].GenerationGap == 1, "%ld", from[2].GenerationGap );
    /* a folder keeps, for the files below it, an entry that is for files only */
    CHECK( from[3].GenerationGap == 1 && from[3].AncestorName, "%ld", from[3].GenerationGap );
    FreeInheritedFromArray( from, 4, NULL );

    acl = dacl( "D:(A;ID;FA;;;WD)(A;ID;FR;;;BU)(A;ID;FX;;;BG)" );
    err = GetInheritanceSourceW( file, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, FALSE, NULL, 0, acl, NULL, &map, from );
    CHECK( !err && from[0].GenerationGap == 1, "%lu %ld", err, from[0].GenerationGap );
    CHECK( from[1].GenerationGap == -1, "%ld", from[1].GenerationGap );
    CHECK( from[2].GenerationGap == 1, "%ld", from[2].GenerationGap );
    FreeInheritedFromArray( from, 3, NULL );
    DeleteFileW( file ); RemoveDirectoryW( sub ); RemoveDirectoryW( dir );
}

static void effective(void)
{
    TRUSTEEA ta = { 0 }; TRUSTEEW tw = { 0 }; ACCESS_MASK rights; DWORD err;
    SID_IDENTIFIER_AUTHORITY nt = { SECURITY_NT_AUTHORITY };
    PSID users, guests, world;
    ACL *acl = dacl( "D:(D;;0x2;;;BG)(A;;0x3;;;BG)(A;;0x4;;;WD)(A;OIIO;0x8;;;BG)(A;;0x10;;;BU)" );

    ConvertStringSidToSidA( "S-1-5-32-546", &guests ); ConvertStringSidToSidA( "S-1-1-0", &world );
    ConvertStringSidToSidA( "S-1-5-32-545", &users ); (void)nt;
    BuildTrusteeWithSidW( &tw, guests );
    err = GetEffectiveRightsFromAclW( acl, &tw, &rights ); CHECK( !err && rights == 5, "%lu %#lx", err, rights );
    BuildTrusteeWithSidW( &tw, world );
    err = GetEffectiveRightsFromAclW( acl, &tw, &rights ); CHECK( !err && rights == 4, "%lu %#lx", err, rights );
    BuildTrusteeWithSidA( &ta, guests ); rights = 0xdead;
    err = GetEffectiveRightsFromAclA( acl, &ta, &rights ); CHECK( !err && rights == 5, "%lu %#lx", err, rights );
    BuildTrusteeWithNameA( &ta, (char *)"Everyone" );
    err = GetEffectiveRightsFromAclA( acl, &ta, &rights ); CHECK( !err && rights == 4, "%lu %#lx", err, rights );
    BuildTrusteeWithNameA( &ta, (char *)"no such account" );
    err = GetEffectiveRightsFromAclA( acl, &ta, &rights ); CHECK( err == ERROR_NONE_MAPPED, "%lu", err );
}

int main(void) { source(); effective(); DONE( "advapi" ); }
