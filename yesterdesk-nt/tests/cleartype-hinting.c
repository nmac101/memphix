/* Checks FT_Load_Glyph_ClearType of Wine's own FreeType (wine/freetype.patch):
 *
 *   cleartype-hinting libfreetype-yesterdesk.so tahoma.ttf
 *
 * Tahoma's "H" at 13 pixels: both stems have the same width, the left one
 * starts a pixel from the edge, and the letter keeps its width of 8 pixels. */
#include <dlfcn.h>
#include <stdio.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#define CHECK( test ) do { if (!(test)) { printf( "line %d: %s\n", __LINE__, #test ); return 1; } } while (0)

int main( int argc, char **argv )
{
    void *lib = argc == 3 ? dlopen( argv[1], RTLD_NOW ) : NULL;
    FT_Error (*init)( FT_Library * ), (*open)( FT_Library, const char *, FT_Long, FT_Face * );
    FT_Error (*size)( FT_Face, FT_UInt, FT_UInt ), (*load)( FT_Face, FT_UInt, FT_Pos );
    FT_UInt (*index)( FT_Face, FT_ULong );
    FT_Pos x[4], left, right;
    FT_Library library;
    FT_Outline *outline;
    FT_Face face;
    int i, j, n = 0;

    CHECK( lib );
    init = dlsym( lib, "FT_Init_FreeType" );
    open = dlsym( lib, "FT_New_Face" );
    size = dlsym( lib, "FT_Set_Pixel_Sizes" );
    index = dlsym( lib, "FT_Get_Char_Index" );
    CHECK( (load = dlsym( lib, "FT_Load_Glyph_ClearType" )) );
    CHECK( !init( &library ) && !open( library, argv[2], 0, &face ) && !size( face, 13, 13 ) );
    CHECK( !load( face, index( face, 'H' ), 8 * 64 ) );
    outline = &face->glyph->outline;
    CHECK( outline->n_points == 12 );
    for (i = 0; i < outline->n_points; i++)  /* the edges of the stems: the points at the top */
    {
        if (outline->points[i].y < 9 * 64) continue;
        CHECK( n < 4 );
        for (j = n++; j && x[j - 1] > outline->points[i].x; j--) x[j] = x[j - 1];
        x[j] = outline->points[i].x;
    }
    CHECK( n == 4 );
    left = x[1] - x[0];
    right = x[3] - x[2];
    printf( "edges %ld %ld %ld %ld\n", x[0], x[1], x[2], x[3] );
    CHECK( left >= 48 && left <= 96 && left - right <= 8 && right - left <= 8 );
    CHECK( x[0] >= 48 && x[0] <= 80 && x[3] < 8 * 64 );
    puts( "ok" );
    return 0;
}
