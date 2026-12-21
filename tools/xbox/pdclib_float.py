"""Splices tools/xbox/pdclib_float.c into nxdk's PDCLib _PDCLIB_print.c so
printf, sprintf and snprintf print %f %e %g (tools/xbox/setup.sh runs it).

Usage: python3 pdclib_float.py <nxdk dir>. Safe to run again: a file that
already has the marker is left alone."""
import pathlib
import sys

MARK = "TYRAX_PDCLIB_FLOAT"
OLD_CASES = """        case 'f':
        case 'F':
        case 'e':
        case 'E':
        case 'g':
        case 'G':
            break;
        case 'a':
        case 'A':
            break;
"""
NEW_CASES = """        case 'f':
        case 'F':
        case 'e':
        case 'E':
        case 'g':
        case 'G':
        case 'a':
        case 'A':
            tyrax_floatformat( *spec, status );
            return ++spec;
"""
OLD_PREC = """        /* Having a precision cancels out any zero flag. */
        status->flags &= ~E_zero;
"""
NEW_PREC = """        /* Having a precision cancels out any zero flag (for integers: the
           float conversions keep it, TYRAX_E_ZERO). */
        if ( status->flags & E_zero ) status->flags |= TYRAX_E_ZERO;
        status->flags &= ~E_zero;
"""
ANCHOR = "const char * _PDCLIB_print( const char * spec, struct _PDCLIB_status_t * status )\n{"


def main() -> int:
    target = pathlib.Path(sys.argv[1]) / "lib/pdclib/functions/_PDCLIB/_PDCLIB_print.c"
    src = target.read_text()
    if MARK in src:
        return 0
    if OLD_CASES not in src or OLD_PREC not in src or src.count(ANCHOR) != 1:
        print(f"[xbox] {target}: not the PDCLib this patch knows; printf keeps no %f")
        return 1
    body = (pathlib.Path(__file__).with_name("pdclib_float.c")).read_text()
    src = src.replace(OLD_CASES, NEW_CASES, 1)
    src = src.replace(OLD_PREC, NEW_PREC, 1)
    src = src.replace(ANCHOR, f"/* {MARK}: spliced in by TyraX Omni */\n{body}\n{ANCHOR}", 1)
    target.write_text(src)
    print("[xbox] PDCLib printf now prints %f %e %g")
    return 0


if __name__ == "__main__":
    sys.exit(main())
