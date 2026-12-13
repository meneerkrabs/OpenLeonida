import unittest
from dataclasses import replace
from typing import Iterable, cast

import action_receipt as receipts
from action_receipt import (
    ActionKey, ActionRequest, EvidenceStamp, QueueAck, TeleportStatus,
    teleport_receipt,
)


class ActionRequestTest(unittest.TestCase):
    def test_requires_an_explicit_valid_identity_and_baseline(self):
        key = ActionKey(0, 'session-a', 'teleport')
        for bad_key, tick, field in (
            (replace(key, request_id=True), 100, 'request_id'),
            (replace(key, request_id=''), 100, 'request_id'),
            (replace(key, session=''), 100, 'session'),
            (replace(key, command=''), 100, 'command'),
            (key, -1, 'after_tick'),
            (key, False, 'after_tick'),
        ):
            with self.subTest(key=bad_key, tick=tick):
                with self.assertRaisesRegex(ValueError, field):
                    ActionRequest(bad_key, after_tick=tick)


class TeleportReceiptTest(unittest.TestCase):
    def setUp(self):
        self.key = ActionKey(42, 'session-a', 'teleport')
        self.request = ActionRequest(self.key, after_tick=100)
        self.ack = QueueAck(EvidenceStamp(self.key, tick=101))

    def test_queue_ack_is_not_completion(self):
        receipt = teleport_receipt(self.request, (1, 2, 3), tolerance=0.5, ack=self.ack)
        self.assertEqual(receipt.status, TeleportStatus.QUEUED)
        self.assertEqual(receipt.request, self.request)
        self.assertEqual(receipt.destination, (1, 2, 3))
        self.assertIsNone(receipt.observed)
        self.assertIsNone(receipt.error)

    def test_queue_evidence_requires_exact_identity_and_fresh_tick(self):
        cases = (
            (None, 'missing queue acknowledgement'),
            (replace(self.ack, error='teleport refused'), 'teleport refused'),
            (replace(self.ack, error=cast(str, 12)), 'invalid queue acknowledgement error'),
            (QueueAck(cast(EvidenceStamp, None)), 'invalid queue acknowledgement stamp'),
            (QueueAck(EvidenceStamp(self.key, 100)), 'stale queue acknowledgement'),
            (QueueAck(EvidenceStamp(self.key, True)), 'invalid queue acknowledgement tick'),
        ) + tuple(
            (QueueAck(EvidenceStamp(replace(self.key, **change), 101)),
             'uncorrelated queue acknowledgement')
            for change in ({'request_id': 43}, {'request_id': 42.0},
                           {'session': 'session-b'}, {'command': 'load_map'})
        )
        for ack, reason in cases:
            with self.subTest(ack=ack):
                receipt = teleport_receipt(self.request, (1, 2, 3), tolerance=0.5, ack=ack)
                self.assertEqual(receipt.status, TeleportStatus.UNKNOWN)
                self.assertEqual(receipt.error, reason)
                self.assertIsNone(receipt.observed)

    def test_position_uses_inclusive_3d_distance(self):
        cases = (
            ((1, 2, 3), 0.0, TeleportStatus.COMPLETED, None),
            ((4, 6, 3), 5.0, TeleportStatus.COMPLETED, None),
            ((4, 6, 4), 26**0.5, TeleportStatus.WRONG_DESTINATION,
             'observed position is outside tolerance'),
        )
        for xyz, distance, status, reason in cases:
            with self.subTest(xyz=xyz):
                evidence = receipts.PositionEvidence(EvidenceStamp(self.key, 102), xyz)
                result = teleport_receipt(self.request, (1, 2, 3), tolerance=5,
                                          ack=self.ack, position=evidence)
                self.assertEqual(result.status, status)
                self.assertEqual(result.observed, xyz)
                assert result.distance is not None
                self.assertAlmostEqual(result.distance, distance)
                self.assertEqual(result.error, reason)

    def test_rejects_stale_unrelated_or_invalid_position_even_if_at_target(self):
        cases = (
            (EvidenceStamp(self.key, 100), (1, 2, 3), 'stale position evidence'),
            (EvidenceStamp(self.key, 101), (1, 2, 3), 'stale position evidence'),
            (EvidenceStamp(self.key, 102), (1, 2, float('nan')), 'invalid position coordinates'),
            (EvidenceStamp(self.key, 102), (1, 2), 'invalid position coordinates'),
            (EvidenceStamp(self.key, 102), (1, 2, True), 'invalid position coordinates'),
        ) + tuple(
            (EvidenceStamp(replace(self.key, **change), 102), (1, 2, 3),
             'uncorrelated position evidence')
            for change in ({'request_id': 43}, {'session': 'session-b'}, {'command': 'load_map'})
        )
        for stamp, xyz, reason in cases:
            with self.subTest(stamp=stamp, xyz=xyz):
                evidence = receipts.PositionEvidence(stamp, cast(receipts.Coordinates, xyz))
                result = teleport_receipt(self.request, (1, 2, 3), tolerance=0.5,
                                          ack=self.ack, position=evidence)
                self.assertEqual(result.status, TeleportStatus.UNKNOWN)
                self.assertEqual(result.error, reason)
                self.assertIsNone(result.observed)
                self.assertIsNone(result.distance)

    def test_position_without_queue_ack_does_not_confirm(self):
        evidence = receipts.PositionEvidence(EvidenceStamp(self.key, 102), (1, 2, 3))
        result = teleport_receipt(self.request, (1, 2, 3), tolerance=0, position=evidence)
        self.assertEqual(result.status, TeleportStatus.UNKNOWN)
        self.assertEqual(result.error, 'missing queue acknowledgement')

    def test_rejects_invalid_expected_coordinates_and_tolerance(self):
        for xyz, tolerance, field in (
            ((1, 2), 0, 'destination'), ((1, 2, float('inf')), 0, 'destination'),
            ((1, 2, 3), -1, 'tolerance'), ((1, 2, 3), True, 'tolerance'),
            ((1, 2, 3), float('nan'), 'tolerance'),
        ):
            with self.subTest(xyz=xyz, tolerance=tolerance):
                with self.assertRaisesRegex(ValueError, field):
                    teleport_receipt(self.request, cast(receipts.Coordinates, xyz),
                                     tolerance=tolerance, ack=self.ack)


class SceneReceiptTest(unittest.TestCase):
    def setUp(self):
        self.key = ActionKey('map-7', 'session-a', 'load_map')
        self.request = ActionRequest(self.key, after_tick=100)
        self.stamp = EvidenceStamp(self.key, 101)

    def test_partial_results_account_for_every_requested_handle(self):
        status = receipts.ObjectStatus
        evidence = (
            receipts.ObjectEvidence(self.stamp, 8, status.FAILED, 'model unavailable'),
            receipts.ObjectEvidence(self.stamp, 4, status.CONFIRMED),
        )
        result = receipts.scene_receipt(self.request, (4, 8, 15), evidence=evidence)
        self.assertEqual(result.request, self.request)
        self.assertEqual((result.requested, result.confirmed, result.failed, result.unknown),
                         (3, 1, 1, 1))
        self.assertEqual(tuple((obj.handle, obj.status, obj.error) for obj in result.objects), (
            (4, status.CONFIRMED, None),
            (8, status.FAILED, 'model unavailable'),
            (15, status.UNKNOWN, 'missing object evidence'),
        ))
        self.assertEqual(result.errors, (
            'object 8: model unavailable', 'object 15: missing object evidence',
        ))
        self.assertFalse(result.complete)

    def test_no_evidence_confirms_nothing(self):
        result = receipts.scene_receipt(self.request, (4, 8))
        self.assertEqual((result.requested, result.confirmed, result.failed, result.unknown),
                         (2, 0, 0, 2))
        self.assertFalse(result.complete)

    def test_scene_complete_requires_every_requested_object_confirmed(self):
        row = receipts.ObjectEvidence(self.stamp, 4, receipts.ObjectStatus.CONFIRMED)
        result = receipts.scene_receipt(self.request, (4, 8), evidence=(row, replace(row, handle=8)))
        self.assertEqual((result.requested, result.confirmed, result.failed, result.unknown),
                         (2, 2, 0, 0))
        self.assertEqual(result.errors, ())
        self.assertTrue(result.complete)

    def test_stale_and_unrelated_evidence_never_counts(self):
        status = receipts.ObjectStatus
        evidence = (
            receipts.ObjectEvidence(replace(self.stamp, tick=100), 4, status.CONFIRMED),
            receipts.ObjectEvidence(EvidenceStamp(replace(self.key, session='old'), 999),
                                    8, status.FAILED, 'error from another session'),
        )
        result = receipts.scene_receipt(self.request, (4, 8), evidence=evidence)
        self.assertEqual((result.requested, result.confirmed, result.failed, result.unknown),
                         (2, 0, 0, 2))
        self.assertEqual(result.rejected_evidence, (
            'object 4: stale object evidence', 'object 8: uncorrelated object evidence',
        ))
        self.assertFalse(result.complete)

    def test_duplicate_current_evidence_is_ambiguous_independent_of_order(self):
        status = receipts.ObjectStatus
        confirmed = receipts.ObjectEvidence(self.stamp, 4, status.CONFIRMED)
        failed = replace(confirmed, status=status.FAILED, error='placement failed')
        for evidence in ((confirmed, failed), (failed, confirmed), (confirmed, confirmed)):
            with self.subTest(evidence=evidence):
                result = receipts.scene_receipt(self.request, (4,), evidence=evidence)
                self.assertEqual((result.confirmed, result.failed, result.unknown), (0, 0, 1))
                self.assertEqual(result.errors, ('object 4: duplicate object evidence',))
                self.assertFalse(result.complete)

    def test_unexpected_and_invalid_handle_evidence_is_reported_but_not_counted(self):
        row = receipts.ObjectEvidence(self.stamp, 4, receipts.ObjectStatus.CONFIRMED)
        evidence = (row, replace(row, handle=8), replace(row, handle=True))
        result = receipts.scene_receipt(self.request, (4, 1), evidence=evidence)
        self.assertEqual((result.requested, result.confirmed, result.failed, result.unknown),
                         (2, 1, 0, 1))
        self.assertEqual(result.errors, (
            'object 8: unexpected object handle', 'invalid object evidence handle',
            'object 1: missing object evidence',
        ))
        self.assertFalse(result.complete)

    def test_invalid_or_inconclusive_outcomes_are_explicit(self):
        status = receipts.ObjectStatus
        evidence = (
            receipts.ObjectEvidence(self.stamp, 4, status.CONFIRMED, 'placement error'),
            receipts.ObjectEvidence(self.stamp, 8, status.FAILED),
            receipts.ObjectEvidence(self.stamp, 15, status.UNKNOWN),
            receipts.ObjectEvidence(self.stamp, 16, cast(receipts.ObjectStatus, 'confirmed')),
            receipts.ObjectEvidence(self.stamp, 23, status.FAILED, cast(str, 12)),
        )
        result = receipts.scene_receipt(self.request, (4, 8, 15, 16, 23), evidence=evidence)
        self.assertEqual((result.requested, result.confirmed, result.failed, result.unknown),
                         (5, 0, 1, 4))
        self.assertEqual(result.errors, (
            'object 4: contradictory confirmed result: placement error',
            'object 8: object placement failed', 'object 15: object outcome unknown',
            'object 16: invalid object outcome', 'object 23: invalid object error',
        ))

    def test_invalid_scene_plans_cannot_produce_a_receipt(self):
        for handles in ((), (4, 4), (True,), (4.0,)):
            with self.subTest(handles=handles):
                with self.assertRaisesRegex(ValueError, 'requested handles'):
                    receipts.scene_receipt(self.request, cast(Iterable[int], handles))

    def test_rejected_evidence_cannot_overwrite_a_fresh_verdict(self):
        status = receipts.ObjectStatus
        fresh = receipts.ObjectEvidence(self.stamp, 4, status.CONFIRMED)
        stale = receipts.ObjectEvidence(replace(self.stamp, tick=100), 4, status.FAILED, 'old')
        for evidence in ((fresh, stale), (stale, fresh)):
            with self.subTest(evidence=evidence):
                result = receipts.scene_receipt(self.request, (4,), evidence=evidence)
                self.assertEqual((result.confirmed, result.failed, result.unknown), (1, 0, 0))
                self.assertEqual(result.errors, ('object 4: stale object evidence',))
                self.assertFalse(result.complete)
