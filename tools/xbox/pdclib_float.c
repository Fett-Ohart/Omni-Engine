/* Floating-point conversions (%f %F %e %E %g %G, %a/%A as %e) for nxdk's
   PDCLib printf family, spliced into _PDCLIB_print.c by tools/xbox/setup.sh.

   PDCLib as nxdk ships it parses these conversions and then prints nothing
   and leaves the double on the argument list, so every argument after it is
   read from the wrong place. This prints them the plain way: the value is
   scaled by powers of ten and rounded into a 64-bit integer, which gives
   the first 17 significant digits; later digits print as 0.
   Part of TyraX Omni (the repository's licence); spliced into PDCLib, which
   is public domain, at setup time.

   Uses PDCLib's own PUT macro and the status fields stringformat uses. */

#define TYRAX_E_ZERO (1u<<17)

static const double tyrax_pow10[] = {
    1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
    1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };

static double tyrax_scale10( double x, int e )
{
    while ( e > 22 ) { x *= 1e22; e -= 22; }
    while ( e < -22 ) { x /= 1e22; e += 22; }
    return e >= 0 ? x * tyrax_pow10[e] : x / tyrax_pow10[-e];
}

/* Rounds a non-negative scaled value to an integer, ties to even (what
   glibc does for exactly representable halves such as 0.5 and 2.5). */
static unsigned long long tyrax_round( double scaled )
{
    unsigned long long r = (unsigned long long)( scaled + 0.5 );
    if ( (double)r - scaled == 0.5 && ( r & 1 ) ) --r;
    return r;
}

/* Writes `digits` decimal digits of v (zero-padded) at out; returns out end. */
static char * tyrax_digits( char * out, unsigned long long v, int digits )
{
    int i;
    for ( i = digits - 1; i >= 0; --i )
    {
        out[i] = (char)( '0' + (int)( v % 10 ) );
        v /= 10;
    }
    return out + digits;
}

/* x >= 0 and finite, prec <= 17 significant digits after the first.
   Sets *mant (prec + 1 digits) and *exp10 so that x ~ mant * 10^(exp10 - prec). */
static void tyrax_sci( double x, int prec, unsigned long long * mant, int * exp10 )
{
    int e = 0;
    unsigned long long limit = 1;
    int i;
    double scaled;
    for ( i = 0; i <= prec; ++i ) limit *= 10;   /* 10^(prec+1) */
    if ( x == 0.0 ) { *mant = 0; *exp10 = 0; return; }
    while ( x >= tyrax_scale10( 1.0, e + 1 ) ) ++e;
    while ( x < tyrax_scale10( 1.0, e ) ) --e;
    scaled = tyrax_scale10( x, prec - e );
    *mant = tyrax_round( scaled );
    if ( *mant >= limit ) { *mant /= 10; ++e; }
    *exp10 = e;
}

/* %e body into out (no sign): d.ddddde+XX */
static char * tyrax_efmt( char * out, double x, int prec, int upper, int alt )
{
    unsigned long long mant;
    int e, ae;
    int sig = prec > 17 ? 17 : prec;
    char digits[20];
    tyrax_sci( x, sig, &mant, &e );
    tyrax_digits( digits, mant, sig + 1 );
    *out++ = digits[0];
    if ( prec > 0 || alt ) *out++ = '.';
    {
        int i;
        for ( i = 1; i <= prec; ++i ) *out++ = i <= sig ? digits[i] : '0';
    }
    *out++ = upper ? 'E' : 'e';
    *out++ = e < 0 ? '-' : '+';
    ae = e < 0 ? -e : e;
    if ( ae >= 100 ) *out++ = (char)( '0' + ae / 100 );
    *out++ = (char)( '0' + ( ae / 10 ) % 10 );
    *out++ = (char)( '0' + ae % 10 );
    return out;
}

/* %f body into out (no sign). */
static char * tyrax_ffmt( char * out, double x, int prec, int upper, int alt )
{
    int sig = prec > 17 ? 17 : prec;
    double scaled = tyrax_scale10( x, sig );
    unsigned long long whole, frac, r;
    int i, n;
    char tmp[24];
    (void)upper;
    /* Keep whole + fraction inside 64 bits: fewer real fraction digits. */
    while ( sig > 0 && scaled >= 1.8e19 ) scaled = tyrax_scale10( x, --sig );
    if ( x >= 1e17 || scaled >= 1.8e19 )
    {
        /* Too big for the 64-bit route: 17 significant digits, then zeros. */
        unsigned long long mant;
        int e;
        char digits[20];
        tyrax_sci( x, 16, &mant, &e );
        tyrax_digits( digits, mant, 17 );
        for ( i = 0; i <= e; ++i ) *out++ = i < 17 ? digits[i] : '0';
        if ( prec > 0 || alt ) *out++ = '.';
        for ( i = 0; i < prec; ++i ) *out++ = '0';
        return out;
    }
    r = tyrax_round( scaled );
    whole = r;
    frac = 0;
    if ( sig > 0 )
    {
        unsigned long long p = 1;
        for ( i = 0; i < sig; ++i ) p *= 10;
        whole = r / p;
        frac = r % p;
    }
    n = 0;
    do { tmp[n++] = (char)( '0' + (int)( whole % 10 ) ); whole /= 10; } while ( whole );
    while ( n > 0 ) *out++ = tmp[--n];
    if ( prec > 0 || alt ) *out++ = '.';
    if ( sig > 0 ) out = tyrax_digits( out, frac, sig );
    for ( i = sig; i < prec; ++i ) *out++ = '0';
    return out;
}

static void tyrax_floatformat( char conv, struct _PDCLIB_status_t * status )
{
    double x;
    char buf[480];
    char * body = buf + 1;
    char * end;
    char sign = 0;
    int upper = ( conv == 'F' || conv == 'E' || conv == 'G' || conv == 'A' );
    int alt = ( status->flags & E_alt ) != 0;
    int prec = status->prec < 0 ? 6 : status->prec;
    int finite = 1;
    _PDCLIB_size_t len, pad;
    if ( prec > 100 ) prec = 100;
    if ( status->flags & E_ldouble )
        x = (double)va_arg( status->arg, long double );
    else
        x = va_arg( status->arg, double );

    if ( x < 0.0 || ( x == 0.0 && 1.0 / x < 0.0 ) ) { sign = '-'; x = -x; }
    else if ( status->flags & E_plus ) sign = '+';
    else if ( status->flags & E_space ) sign = ' ';

    if ( x != x || x - x != 0.0 )
    {
        const char * word = x != x ? ( upper ? "NAN" : "nan" ) : ( upper ? "INF" : "inf" );
        memcpy( body, word, 3 );
        end = body + 3;
        finite = 0;
    }
    else if ( conv == 'f' || conv == 'F' )
    {
        end = tyrax_ffmt( body, x, prec, upper, alt );
    }
    else if ( conv == 'g' || conv == 'G' )
    {
        unsigned long long mant;
        int e;
        int p = prec == 0 ? 1 : prec;
        if ( p > 17 ) p = 17;
        tyrax_sci( x, p - 1, &mant, &e );
        if ( x == 0.0 ) e = 0;
        if ( e >= -4 && e < p )
            end = tyrax_ffmt( body, x, p - 1 - e, upper, alt );
        else
            end = tyrax_efmt( body, x, p - 1, upper, alt );
        if ( ! alt )
        {
            /* Strip trailing zeros of the fraction (and a bare point). */
            char * point = memchr( body, '.', (size_t)( end - body ) );
            if ( point != NULL )
            {
                char * expo = point;
                char * cut;
                while ( expo < end && *expo != 'e' && *expo != 'E' ) ++expo;
                cut = expo;
                while ( cut > point + 1 && cut[-1] == '0' ) --cut;
                if ( cut == point + 1 ) --cut;
                memmove( cut, expo, (size_t)( end - expo ) );
                end = cut + ( end - expo );
            }
        }
    }
    else
    {
        end = tyrax_efmt( body, x, prec, upper, alt );
    }

    len = (_PDCLIB_size_t)( end - body ) + ( sign ? 1 : 0 );
    pad = status->width > len ? status->width - len : 0;
    /* PDCLib drops E_zero when a precision is given (right for integers);
       the splice keeps a copy in TYRAX_E_ZERO for the float conversions. */
    int zero = finite && ( status->flags & ( E_zero | TYRAX_E_ZERO ) );
    if ( ! ( status->flags & E_minus ) && ! zero )
    {
        while ( pad > 0 ) { PUT( ' ' ); ++(status->current); --pad; }
    }
    if ( sign ) { PUT( sign ); ++(status->current); }
    if ( ! ( status->flags & E_minus ) )
    {
        while ( pad > 0 ) { PUT( '0' ); ++(status->current); --pad; }
    }
    {
        const char * c;
        for ( c = body; c < end; ++c ) { PUT( *c ); ++(status->current); }
    }
    while ( pad > 0 ) { PUT( ' ' ); ++(status->current); --pad; }
    if ( status->i >= status->n && status->n > 0 && status->stream == NULL )
    {
        status->s[status->n - 1] = '\0';
    }
}
