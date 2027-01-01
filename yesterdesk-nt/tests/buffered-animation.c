/* The buffered painting functions of uxtheme, against their documentation.
 * Prints one line per check and the number that failed.
 *   x86_64-w64-mingw32-gcc buffered-animation.c -o buffered-animation.exe -luxtheme -lgdi32 -luser32 */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <uxtheme.h>
#include <stdio.h>

static int failed, paints, frames, values[1000], count, plain;
static BOOL log_pixel = TRUE;

static void check( BOOL ok, const char *what, long a, long b )
{
    if (!ok) failed++;
    printf( "%s %s (%ld %ld)\n", ok ? "ok  " : "FAIL", what, a, b );
}

static LRESULT CALLBACK proc( HWND w, UINT msg, WPARAM wp, LPARAM lp )
{
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint( w, &ps );

        paints++;
        if (BufferedPaintRenderAnimation( w, dc ))
        {
            frames++;
            if (count < 1000) values[count++] = GetRValue( GetPixel( dc, ps.rcPaint.left + 5, ps.rcPaint.top + 5 ) );
        }
        else plain++;
        EndPaint( w, &ps );
        return 0;
    }
    return DefWindowProcA( w, msg, wp, lp );
}

static void pump( DWORD ms )
{
    DWORD end = GetTickCount() + ms;
    MSG msg;
    int left;

    while ((left = end - GetTickCount()) > 0)
    {
        MsgWaitForMultipleObjects( 0, NULL, FALSE, left, QS_ALLINPUT );
        while (PeekMessageA( &msg, 0, 0, 0, PM_REMOVE )) DispatchMessageA( &msg );
    }
}

static void fill( HDC dc, const RECT *rect, COLORREF color )
{
    HBRUSH brush = CreateSolidBrush( color );
    FillRect( dc, rect, brush );
    DeleteObject( brush );
}

/* the highest index among 300 new GDI handles: it grows when handles leak */
static int highest_handle(void)
{
    HGDIOBJ pens[300];
    int i, highest = 0;

    for (i = 0; i < 300; i++)
    {
        pens[i] = CreatePen( PS_SOLID, 1, i );
        if (LOWORD( pens[i] ) > highest) highest = LOWORD( pens[i] );
    }
    for (i = 0; i < 300; i++) DeleteObject( pens[i] );
    return highest;
}

/* starts a fade from black to white; returns what Begin gave */
static int fade( HWND w, const RECT *rect, int style, DWORD duration, BP_BUFFERFORMAT format, BOOL update )
{
    BP_ANIMATIONPARAMS p = { sizeof(p), 0, style, duration };
    HDC dc = GetDC( w ), from = (HDC)1, to = (HDC)1;
    HANIMATIONBUFFER h = BeginBufferedAnimation( w, dc, rect, format, NULL, &p, &from, &to );
    int ret = !h ? 0 : from ? 2 : 1;

    if (h && from) fill( from, rect, RGB(0,0,0) );
    if (h && to) fill( to, rect, RGB(255,255,255) );
    if (h) check( EndBufferedAnimation( h, update ) == S_OK, "EndBufferedAnimation", ret, 0 );
    ReleaseDC( w, dc );
    return ret;
}

static int pixel( HWND w, int x, int y )
{
    HDC dc = GetDC( w );
    COLORREF c = GetPixel( dc, x, y );
    ReleaseDC( w, dc );
    return GetRValue( c );
}

static void reset( HWND w, COLORREF color )
{
    RECT r;
    HDC dc = GetDC( w );

    BufferedPaintStopAllAnimations( w );
    pump( 20 );
    GetClientRect( w, &r );
    fill( dc, &r, color );
    ReleaseDC( w, dc );
    paints = frames = plain = count = 0;
}

int main(void)
{
    WNDCLASSA wc = { 0, proc, 0, 0, GetModuleHandleA( NULL ), 0, 0, 0, 0, "fade" };
    RECT all = { 0, 0, 100, 60 }, left = { 0, 0, 40, 60 }, right = { 50, 0, 90, 60 }, hole = { 10, 10, 20, 20 };
    static const int formats[] = { BPBF_COMPATIBLEBITMAP, BPBF_DIB, BPBF_TOPDOWNDIB };
    BOOL animate = FALSE, effects = FALSE;
    HPAINTBUFFER buffer;
    BP_PAINTPARAMS pp = { sizeof(pp) };
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    HANIMATIONBUFFER h;
    BP_ANIMATIONPARAMS p = { sizeof(p), 0, BPAS_LINEAR, 300 };
    HDC dc, mem, from, to;
    DWORD before, after;
    RGBQUAD *bits;
    HWND w, w2;
    int i, r, mid, low, width;

    setvbuf( stdout, NULL, _IONBF, 0 );
    RegisterClassA( &wc );
    w = CreateWindowA( "fade", "", WS_POPUP | WS_VISIBLE, 10, 10, 100, 60, 0, 0, 0, 0 );
    pump( 200 );
    SystemParametersInfoA( SPI_GETCLIENTAREAANIMATION, 0, &animate, 0 );
    SystemParametersInfoA( SPI_GETUIEFFECTS, 0, &effects, 0 );
    printf( "client area animation %d, effects %d\n", animate, effects );
    check( BufferedPaintInit() == S_OK, "BufferedPaintInit", 0, 0 );

    for (i = 0; i < 3; i++)
    {
        reset( w, RGB(0,0,255) );
        r = fade( w, &all, BPAS_LINEAR, 400, formats[i], TRUE );
        check( r == 2, "a fade gives both DCs; format", formats[i], r );
        check( pixel( w, 5, 5 ) == 0, "the first frame is the initial state", pixel( w, 5, 5 ), 0 );
        pump( 200 );
        mid = count ? values[count - 1] : -1;
        check( mid > 80 && mid < 160, "half way, half the colour", mid, 128 );
        pump( 400 );
        for (r = 1, low = 0; r < count; r++) if (values[r] < values[r - 1]) low++;
        check( frames >= 8 && !low, "frames, steps back", frames, low );
        printf( "     frames:" );
        for (r = 0; r < count; r++) printf( " %d", values[r] );
        printf( "\n" );
        check( plain == 1, "one ordinary WM_PAINT at the end", plain, 1 );
        paints = 0;
        pump( 300 );
        check( !paints, "nothing is painted after the end", paints, 0 );
    }

    reset( w, RGB(0,0,255) );
    r = fade( w, &all, BPAS_LINEAR, 0, BPBF_COMPATIBLEBITMAP, TRUE );
    check( r == 1 && pixel( w, 5, 5 ) == 255, "duration 0: only the final DC, painted at once", r, pixel( w, 5, 5 ) );
    reset( w, RGB(0,0,255) );
    r = fade( w, &all, BPAS_NONE, 300, BPBF_COMPATIBLEBITMAP, TRUE );
    check( r == 1 && pixel( w, 5, 5 ) == 255, "BPAS_NONE: the same", r, pixel( w, 5, 5 ) );
    for (i = BPAS_CUBIC; i <= BPAS_SINE; i++)
    {
        reset( w, RGB(0,0,255) );
        r = fade( w, &all, i, 300, BPBF_COMPATIBLEBITMAP, TRUE );
        pump( 400 );
        check( r == 2 && frames > 4, "cubic and sine fade too", r, frames );
    }

    SystemParametersInfoA( SPI_SETCLIENTAREAANIMATION, 0, (void *)FALSE, 0 );
    reset( w, RGB(0,0,255) );
    r = fade( w, &all, BPAS_LINEAR, 300, BPBF_COMPATIBLEBITMAP, TRUE );
    pump( 100 );
    check( r == 1 && !paints && pixel( w, 5, 5 ) == 255, "client area animation off: no fade", r, paints );
    SystemParametersInfoA( SPI_SETCLIENTAREAANIMATION, 0, (void *)(INT_PTR)animate, 0 );
    SystemParametersInfoA( SPI_SETUIEFFECTS, 0, (void *)FALSE, 0 );
    reset( w, RGB(0,0,255) );
    r = fade( w, &all, BPAS_LINEAR, 300, BPBF_COMPATIBLEBITMAP, TRUE );
    check( r == 1, "all effects off: no fade", r, 1 );
    SystemParametersInfoA( SPI_SETUIEFFECTS, 0, (void *)(INT_PTR)effects, 0 );

    reset( w, RGB(200,0,0) );
    r = fade( w, &all, BPAS_LINEAR, 300, BPBF_COMPATIBLEBITMAP, FALSE );
    pump( 150 );
    check( r == 2 && !paints && pixel( w, 5, 5 ) == 200, "End(FALSE) paints and starts nothing", paints, pixel( w, 5, 5 ) );

    fade( w, &all, BPAS_LINEAR, 1000, BPBF_COMPATIBLEBITMAP, TRUE );
    pump( 100 );
    r = frames;
    check( BufferedPaintStopAllAnimations( w ) == S_OK && r, "BufferedPaintStopAllAnimations", r, 0 );
    paints = 0;
    pump( 200 );
    check( !paints, "no frames after it", paints, 0 );

    reset( w, RGB(0,0,255) );
    fade( w, &left, BPAS_LINEAR, 300, BPBF_COMPATIBLEBITMAP, TRUE );
    fade( w, &right, BPAS_LINEAR, 1000, BPBF_COMPATIBLEBITMAP, TRUE );
    pump( 500 );
    check( pixel( w, 5, 5 ) >= 200 && pixel( w, 55, 5 ) > 90 && pixel( w, 55, 5 ) < 170, "two places of a window fade on their own", pixel( w, 5, 5 ), pixel( w, 55, 5 ) );

    reset( w, RGB(0,0,255) );
    fade( w, &all, BPAS_LINEAR, 1000, BPBF_COMPATIBLEBITMAP, TRUE );
    pump( 100 );
    plain = 0;
    InvalidateRect( w, NULL, FALSE );
    UpdateWindow( w );
    check( plain == 1, "a WM_PAINT that the program asked for is its own", plain, 1 );

    /* blending: half of white over blue, however often it is painted */
    reset( w, RGB(0,0,255) );
    pp.pBlendFunction = &blend;
    dc = GetDC( w );
    from = to = NULL;
    h = BeginBufferedAnimation( w, dc, &all, BPBF_TOPDOWNDIB, &pp, &p, &from, &to );
    check( h && from && to, "a fade with a blend function", h != 0, 0 );
    if (h)
    {
        for (i = 0; i < 2; i++)
        {
            BITMAP bm;
            HBITMAP bitmap = GetCurrentObject( i ? to : from, OBJ_BITMAP );
            GetObjectA( bitmap, sizeof(bm), &bm );
            for (r = 0; r < 100 * 60; r++) ((DWORD *)bm.bmBits)[r] = i ? 0x80808080 : 0;
        }
        EndBufferedAnimation( h, TRUE );
        check( pixel( w, 5, 5 ) == 0 && GetBValue( GetPixel( dc, 5, 5 ) ) == 255, "starts as what was there", pixel( w, 5, 5 ), 0 );
        pump( 270 );
        check( count && values[count - 1] > 70 && values[count - 1] <= 128, "the last frame is half white", count ? values[count - 1] : -1, 128 );
    }
    else failed++;

    /* a destroyed window takes its fade along */
    BufferedPaintStopAllAnimations( w );
    BufferedPaintUnInit();
    for (i = 0; i < 30; i++)
    {
        if (i == 10) before = highest_handle(); /* the first rounds fill caches */
        BufferedPaintInit();
        w2 = CreateWindowA( "fade", "", WS_POPUP | WS_VISIBLE, 200, 10, 100, 60, 0, 0, 0, 0 );
        r = fade( w2, &all, BPAS_LINEAR, 5000, BPBF_COMPATIBLEBITMAP, TRUE );
        pump( 40 );
        DestroyWindow( w2 );
        BufferedPaintUnInit();
    }
    after = highest_handle();
    check( after <= before + 2, "highest GDI handle before and after 20 windows destroyed in a fade", before, after );

    check( !BeginBufferedAnimation( NULL, dc, &all, BPBF_DIB, NULL, &p, &from, &to ), "no window", 0, 0 );
    check( !from && !to, "gives no DCs", 0, 0 );
    check( !BeginBufferedAnimation( w, NULL, &all, BPBF_DIB, NULL, &p, &from, &to ), "no target", 0, 0 );
    check( !BeginBufferedAnimation( w, dc, NULL, BPBF_DIB, NULL, &p, &from, &to ), "no rectangle", 0, 0 );
    check( !BeginBufferedAnimation( w, dc, &all, BPBF_DIB, NULL, NULL, &from, &to ), "no parameters", 0, 0 );
    check( !BufferedPaintRenderAnimation( w, dc ), "nothing to render", 0, 0 );
    check( FAILED(EndBufferedAnimation( NULL, TRUE )), "EndBufferedAnimation(NULL)", 0, 0 );

    /* buffered painting */
    check( BufferedPaintClear( NULL, NULL ) == E_FAIL, "BufferedPaintClear(NULL)", BufferedPaintClear( NULL, NULL ), E_FAIL );
    reset( w, RGB(200,0,0) );
    pp.pBlendFunction = NULL;
    pp.prcExclude = &hole;
    buffer = BeginBufferedPaint( dc, &all, BPBF_COMPATIBLEBITMAP, &pp, &mem );
    fill( mem, &all, RGB(100,0,0) );
    EndBufferedPaint( buffer, TRUE );
    check( pixel( w, 5, 5 ) == 100 && pixel( w, 15, 15 ) == 200, "prcExclude keeps the target's pixels", pixel( w, 5, 5 ), pixel( w, 15, 15 ) );
    pp.prcExclude = NULL;
    buffer = BeginBufferedPaint( dc, &all, BPBF_TOPDOWNMONODIB, &pp, &mem );
    fill( mem, &all, RGB(255,255,255) );
    GdiFlush();
    bits = NULL;
    GetBufferedPaintBits( buffer, &bits, &width );
    r = bits ? *(BYTE *)bits : -1;
    EndBufferedPaint( buffer, TRUE );
    check( r == 255 && pixel( w, 5, 5 ) == 255, "white in a monochrome buffer", r, pixel( w, 5, 5 ) );
    fflush( stdout );
    buffer = BeginBufferedPaint( dc, &all, BPBF_COMPATIBLEBITMAP, NULL, NULL );
    check( TRUE, "BeginBufferedPaint without a place for the DC returns", buffer != 0, 0 );
    if (buffer) EndBufferedPaint( buffer, FALSE );
    ReleaseDC( w, dc );
    printf( "%d failed\n", failed );
    return failed != 0;
}
