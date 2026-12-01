"""Read-only accounting and bounded input reuse; no thermal evolution is evaluated."""
import gzip
import hashlib
import math
import re
from decimal import Decimal, localcontext
from fractions import Fraction
from pathlib import Path
import electrical_heat as heat

require, decode, digest = heat.require, heat.decode, heat.digest
D = Decimal.from_float
MAX_BYTES = 32 * 1024 * 1024
HEX = re.compile(r'[-+]?0x[0-9a-f]+(?:\.[0-9a-f]*)?p[-+]?\d+', re.I)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def read(path, limit=MAX_BYTES):
    # Reuse the established no-follow/regular-file reader within its 16MiB
    # bound. Larger all-column receipts get the same bounded file discipline.
    path = Path(path)
    if path.stat().st_size <= heat.LIMIT:
        return heat.read(path)
    import os, stat
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    try:
        info = os.fstat(fd)
        require(stat.S_ISREG(info.st_mode) and 0 < info.st_size <= limit, 'regular bounded receipt required')
        with os.fdopen(fd, 'rb', closefd=False) as stream:
            raw = stream.read(limit + 1)
        require(len(raw) == info.st_size, 'receipt changed during read')
        return raw
    finally:
        os.close(fd)


def pinned(path, expected):
    digest(expected)
    raw = read(path)
    require(sha(raw) == expected, 'pinned input SHA256 mismatch')
    return raw


def member(root, name):
    p = Path(name)
    require(not p.is_absolute() and p.parts and all(x not in ('..', '.') for x in p.parts), 'receipt path escapes evidence root')
    root = Path(root).absolute()
    current = root
    require(not root.is_symlink(), 'symlink evidence root')
    for part in p.parts:
        current /= part
        require(not current.is_symlink(), 'symlink receipt path')
    return current


def manifested(root, manifest, name, compressed):
    require(name in manifest, 'receipt missing from manifest')
    record = manifest[name]
    if not compressed:
        raw = pinned(member(root, name), record)
        return raw, {'path': name, 'sha256': record, 'bytes': len(raw), 'storage_path': name, 'storage_sha256': record}
    require(isinstance(record, dict), 'compressed manifest record')
    expected = record['sha256']; digest(expected)
    heat.integer(record['bytes'], 1, MAX_BYTES)
    direct = member(root, name)
    if direct.exists():
        storage_name, storage_sha = name, expected
        raw = pinned(direct, expected)
    else:
        storage_name, storage_sha = record['compressed'], record['compressed_sha256']
        zipped = pinned(member(root, storage_name), storage_sha)
        require(len(zipped) == record['compressed_bytes'], 'compressed size mismatch')
        import io
        with gzip.GzipFile(fileobj=io.BytesIO(zipped)) as stream:
            raw = stream.read(MAX_BYTES + 1)
        require(len(raw) <= MAX_BYTES, 'decompressed receipt bound')
        require(sha(raw) == expected, 'decompressed SHA256 mismatch')
    require(len(raw) == record['bytes'], 'receipt size mismatch')
    return raw, {'path': name, 'sha256': expected, 'bytes': len(raw), 'storage_path': storage_name, 'storage_sha256': storage_sha}


def hex_number(token):
    require(len(token) <= 40 and HEX.fullmatch(token), 'finite hex binary64 token required')
    value = float.fromhex(token)
    require(math.isfinite(value), 'nonfinite packet number')
    return value


def close(actual, expected, *scale):
    """Input-scaled consistency only; no physical-accuracy acceptance claim."""
    require(all(type(v) in (int, float) for v in (actual, expected, *scale)), 'accounting values must be numeric, not booleans')
    actual, expected = float(actual), float(expected)
    require(all(math.isfinite(v) for v in (actual, expected, *scale)), 'nonfinite accounting value')
    with localcontext() as context:
        context.prec = 80
        error = abs(D(actual) - D(expected))
        # Match the producer's input-linked accounting scale; never a 1J floor.
        bound = D(32768 * math.ulp(1.0)) * sum((abs(D(v)) for v in (actual, expected, *scale)), Decimal(0))
        bound += sum((64 * D(math.ulp(v)) for v in (actual, expected, *scale)), Decimal(0))
        require(error <= bound, 'energy/readback consistency mismatch')
        return float(error)


class Account:
    """Compare supplied J with observed state J; never computes a solved state."""
    def __init__(self, initial):
        self.initial = tuple(float(v) for v in initial)
        self.old = self.initial
        self.total = Decimal(0)
        self.steps = 0
        self.maximum_residual_j = 0.0

    def observe(self, amount, energies):
        require(len(energies) == 2 and all(math.isfinite(x) and x >= 0 for x in energies), 'invalid stored energy')
        with localcontext() as context:
            context.prec = 80
            change = sum((D(v) for v in energies), Decimal(0)) - sum((D(v) for v in self.old), Decimal(0))
            close(float(change), amount, *self.old, *energies)
            self.total += D(amount)
            residual = sum((D(v) for v in energies), Decimal(0)) - sum((D(v) for v in self.initial), Decimal(0)) - self.total
            close(float(residual), 0.0, *self.initial, *energies, float(self.total))
            self.maximum_residual_j = max(self.maximum_residual_j, abs(float(residual)))
        self.old = tuple(energies)
        self.steps += 1


def observation(tick, rate, energy, capacity, reference, initial, supplied, heater=None):
    time = Fraction(tick, rate)
    rise = [e/c for e, c in zip(energy, capacity)]
    with localcontext() as context:
        context.prec = 80
        change = [float((D(e)-D(i))/D(c)) for e, i, c in zip(energy, initial, capacity)]
        residual = float(sum((D(e)-D(i) for e, i in zip(energy, initial)), Decimal(0)) - D(supplied))
    return dict(tick=tick, time_num=time.numerator, time_den=time.denominator,
                supplied_j=supplied, stored_energy_j=list(energy), rise_above_reference_k=rise,
                change_from_initial_k=change, absolute_k=[reference+x for x in rise],
                balance_residual_j=residual, heater_source_j=heater)


def json_lines(raw):
    lines = raw.splitlines()
    require(1 <= len(lines) <= 10002, 'observation count bound')
    return [decode(line) for line in lines]
