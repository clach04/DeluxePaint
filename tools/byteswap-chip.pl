#!/usr/bin/perl
# Byte-swap hex literals inside __chip data blocks of a src/*.c file,
# emitting the transformed copy to stdout. src/ is never modified.
#
# Why: __chip SHORT/UWORD arrays (icons, sprites, pen strip) hold
# 16-bit words whose Amiga (big-endian) in-memory byte order is the
# data contract: consumers read them BYTEWISE (BltTemplate with
# srcMod=2, plane pointers into MagBits/BltBitMap, sprite DMA).
# Compiled on a little-endian host a literal 0xFFE0 lands in memory
# as E0 FF, so bytewise readers see 11100000 11111111 instead of
# 11111111 11100000 (measured: control-panel icons garbled while
# SHORT-value reads of the same data looked correct).
#
# Only literals inside `__chip <type> IDENT[...] = { ... };` blocks
# are touched; comments inside blocks are preserved untouched.
# Usage: byteswap-chip.pl <file.c>   (output: transformed source)
use strict;
use warnings;

my $file = shift @ARGV or die "usage: $0 file.c\n";
open my $fh, '<', $file or die "$file: $!";
local $/;
my $src = <$fh>;
close $fh;

$src =~ s{ (__chip\s+(?:short|SHORT|UWORD|USHORT)\s+\w+\s*\[[^\]]*\]\s*=\s*\{)
            (.*?)
            (\} \s*;) }
{
    my ($pre, $body, $post) = ($1, $2, $3);
    $body =~ s{ (/\*.*?\*/) | (0[xX][0-9a-fA-F]+) }
    {
        if (defined $1) { $1 }
        else {
            my $v = hex($2);
            my $s = (($v & 0xff) << 8) | (($v >> 8) & 0xff);
            sprintf "0x%04X", $s;
        }
    }gsex;
    $pre . $body . $post;
}gsex;

print $src;
