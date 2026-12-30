"""CryptoPlatform Proof Anchor v1: off-chain salted Merkle commitments.

Only the root is sent to wallet RPC. Keep source bytes, random nonce, scope,
leaf index/count and proof siblings private; share with a verifier selectively.
This module checks inclusion in a supplied root, not blockchain finality or
identity, authorship, delivery, service quality, or truth of the content.
"""
from dataclasses import dataclass
import hashlib
import hmac
import secrets

DOMAIN = b"CryptoPlatform/ProofAnchor/v1\x00"
HASH_SIZE = 32
MAX_COUNT = (1 << 32) - 1


def _hash(data: bytes) -> bytes:
    return hashlib.sha256(data).digest()


def _is_hash(x: bytes) -> bool:
    return isinstance(x, bytes) and len(x) == HASH_SIZE


def _u64(n: int) -> bytes:
    return n.to_bytes(8, "big")


def commitment(scope: bytes, payload: bytes, nonce: bytes) -> bytes:
    """scope is a nonempty application/domain identifier, payload canonical bytes.

    nonce must be an independently generated 32-byte cryptographic secret.
    """
    if not isinstance(scope, bytes) or not 1 <= len(scope) <= 255:
        raise ValueError("scope must contain 1..255 bytes")
    if not isinstance(payload, bytes) or not _is_hash(nonce):
        raise ValueError("payload must be bytes and nonce must contain 32 bytes")
    return _hash(DOMAIN + b"\x00" + bytes([len(scope)]) + scope
                 + nonce + _u64(len(payload)) + payload)


def new_commitment(scope: bytes, payload: bytes) -> tuple[bytes, bytes]:
    """Return (leaf, secret nonce), never send the nonce on-chain."""
    nonce = secrets.token_bytes(HASH_SIZE)
    return commitment(scope, payload, nonce), nonce


def _parent(left: bytes, right: bytes) -> bytes:
    return _hash(DOMAIN + b"\x01" + left + right)


def _root(count: int, tree_root: bytes) -> bytes:
    # Bind the total number of leaves to the root, including singleton batches.
    return _hash(DOMAIN + b"\x02" + _u64(count) + tree_root)


@dataclass(frozen=True)
class InclusionProof:
    index: int
    count: int
    siblings: tuple[bytes, ...]


class MerkleBatch:
    def __init__(self, leaves):
        level = tuple(leaves)
        if not 1 <= len(level) <= MAX_COUNT or not all(_is_hash(x) for x in level):
            raise ValueError("one or more 32-byte leaves required")
        self.count = len(level)
        self._levels = [level]
        while len(level) > 1:
            # An odd final node is promoted, never duplicated.
            level = tuple(
                _parent(level[i], level[i + 1]) if i + 1 < len(level) else level[i]
                for i in range(0, len(level), 2)
            )
            self._levels.append(level)
        self.root = _root(self.count, level[0])

    def proof(self, index: int) -> InclusionProof:
        if type(index) is not int or not 0 <= index < self.count:
            raise IndexError("leaf index out of bounds")
        pos = index
        siblings = []
        for level in self._levels[:-1]:
            other = pos ^ 1
            if other < len(level):
                siblings.append(level[other])
            pos //= 2
        return InclusionProof(index, self.count, tuple(siblings))


def verify(leaf: bytes, proof: InclusionProof, expected_root: bytes) -> bool:
    if not _is_hash(leaf) or not _is_hash(expected_root):
        return False
    if not isinstance(proof, InclusionProof):
        return False
    if type(proof.index) is not int or type(proof.count) is not int:
        return False
    if not 1 <= proof.count <= MAX_COUNT or not 0 <= proof.index < proof.count:
        return False
    if not isinstance(proof.siblings, tuple) or len(proof.siblings) > 32:
        return False
    if not all(_is_hash(x) for x in proof.siblings):
        return False
    cur = leaf
    pos, width, offset = proof.index, proof.count, 0
    while width > 1:
        if (pos ^ 1) < width:
            if offset >= len(proof.siblings):
                return False
            sibling = proof.siblings[offset]
            offset += 1
            cur = _parent(sibling, cur) if pos & 1 else _parent(cur, sibling)
        pos //= 2
        width = (width + 1) // 2
    return offset == len(proof.siblings) and hmac.compare_digest(
        _root(proof.count, cur), expected_root
    )


def _hash_from_hex(value) -> bytes:
    if not isinstance(value, str) or len(value) != 64:
        raise ValueError("expected 64 hex characters")
    decoded = bytes.fromhex(value)
    if len(decoded) != HASH_SIZE or decoded == bytes(HASH_SIZE):
        raise ValueError("expected a nonzero 32-byte value")
    return decoded


def verify_anchored(leaf: bytes, proof: InclusionProof, rpc_result: dict,
                    expected_genesis: bytes, min_confirmations: int = 1) -> bool:
    """Check a Merkle proof against a current result from a trusted/validated node.

    This is not a light-client consensus verifier. The caller must query its
    own trusted node again after reorgs and enforce its confirmation policy.
    """
    if not isinstance(rpc_result, dict) or not _is_hash(expected_genesis):
        return False
    if type(min_confirmations) is not int or min_confirmations < 1:
        return False
    if (rpc_result.get("status") != "OK"
            or type(rpc_result.get("confirmations")) is not int
            or rpc_result["confirmations"] < min_confirmations
            or type(rpc_result.get("height")) is not int
            or rpc_result["height"] < 1):
        return False
    try:
        root = _hash_from_hex(rpc_result.get("root"))
        genesis = _hash_from_hex(rpc_result.get("genesis_hash"))
        _hash_from_hex(rpc_result.get("block_hash"))
    except (ValueError, TypeError):
        return False
    return hmac.compare_digest(genesis, expected_genesis) and verify(leaf, proof, root)
