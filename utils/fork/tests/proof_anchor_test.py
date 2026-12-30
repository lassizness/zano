"""Offline Merkle proofs; no credentials, daemons, or network needed."""
from dataclasses import replace
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from proof_anchor import commitment, new_commitment, MerkleBatch, verify, verify_anchored


class ProofAnchorTests(unittest.TestCase):
    def leaves(self, n):
        return [commitment(b"test.invoice.v1", bytes([i]), bytes([i + 1]) * 32)
                for i in range(n)]

    def test_sizes_and_all_positions(self):
        for size in (1, 2, 3, 5, 6, 8, 17, 127):
            leaves = self.leaves(size)
            batch = MerkleBatch(leaves)
            for i, leaf in enumerate(leaves):
                self.assertTrue(verify(leaf, batch.proof(i), batch.root))
                self.assertFalse(verify(bytes(32), batch.proof(i), batch.root))

    def test_tampering(self):
        leaves = self.leaves(5)
        batch = MerkleBatch(leaves)
        p = batch.proof(0)
        self.assertFalse(verify(leaves[0], replace(p, index=1), batch.root))
        self.assertFalse(verify(leaves[0], replace(p, count=6), batch.root))
        self.assertFalse(verify(leaves[0], replace(p, siblings=p.siblings[:-1]), batch.root))
        self.assertFalse(verify(leaves[0], replace(p, siblings=p.siblings + (bytes(32),)), batch.root))
        self.assertFalse(verify(leaves[0], replace(p, siblings=(bytes(32),) + p.siblings[1:]), batch.root))
        self.assertFalse(verify(leaves[0], replace(p, index=-1), batch.root))
        self.assertFalse(verify(leaves[0], replace(p, count=2**32), batch.root))
        self.assertFalse(verify(leaves[0], p, MerkleBatch(leaves[::-1]).root))

    def test_protocol_vector(self):
        scope = b"cp.invoice.v1"
        leaves = [commitment(scope, payload, bytes([i]) * 32)
                  for i, payload in ((1, b"order-1"), (2, b"order-2"), (3, b"order-3"))]
        self.assertEqual(leaves[0].hex(), "5baabc4c7da73c52f495223f135ab62bcac48b2d21631e799a44090518e98ca9")
        self.assertEqual(MerkleBatch(leaves).root.hex(), "611b9b8d7131539bfe53d1cf527a350be80763e19c659507c76eb5f066067de2")

    def test_domain_and_nonce(self):
        leaf, nonce = new_commitment(b"test.invoice.v1", b"event")
        self.assertEqual(leaf, commitment(b"test.invoice.v1", b"event", nonce))
        self.assertNotEqual(leaf, commitment(b"test.delivery.v1", b"event", nonce))
        self.assertNotEqual(leaf, commitment(b"test.invoice.v1", b"modified", nonce))
        self.assertNotEqual(leaf, commitment(b"test.invoice.v1", b"event", bytes(32)))

    def test_node_receipt_policy(self):
        leaf = self.leaves(1)[0]
        batch = MerkleBatch([leaf])
        genesis = bytes([7]) * 32
        response = dict(status="OK", root=batch.root.hex(), genesis_hash=genesis.hex(),
                        block_hash=(bytes([8]) * 32).hex(), height=20, confirmations=8)
        self.assertTrue(verify_anchored(leaf, batch.proof(0), response, genesis, 6))
        self.assertFalse(verify_anchored(leaf, batch.proof(0), response, genesis, 9))
        self.assertFalse(verify_anchored(leaf, batch.proof(0), response, bytes(32), 6))
        self.assertFalse(verify_anchored(leaf, batch.proof(0), dict(response, status="NOT_FOUND"), genesis))
        self.assertFalse(verify_anchored(leaf, batch.proof(0), dict(response, root="00"*32), genesis))
        self.assertFalse(verify_anchored(leaf, batch.proof(0), dict(response, confirmations=True), genesis))

    def test_invalid_inputs(self):
        with self.assertRaises(ValueError):
            MerkleBatch([])
        with self.assertRaises(ValueError):
            MerkleBatch([b"short"])
        with self.assertRaises(ValueError):
            commitment(b"", b"event", bytes(32))
        with self.assertRaises(ValueError):
            commitment(b"test", b"event", b"short")


if __name__ == "__main__":
    unittest.main()
