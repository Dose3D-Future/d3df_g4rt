import sys
from pathlib import Path

import numpy as np
import pydicom
import pytest
from pydicom.dataset import Dataset, FileMetaDataset
from pydicom.uid import (
    CTImageStorage,
    ExplicitVRLittleEndian,
    PYDICOM_IMPLEMENTATION_UID,
    generate_uid,
)

PYTHON_DIR = Path(__file__).resolve().parents[1]
if str(PYTHON_DIR) not in sys.path:
    sys.path.insert(0, str(PYTHON_DIR))

from dicom_rtstruct import RtStructSvc


def _make_base_metadata() -> Dataset:
    ds = Dataset()
    ds.preamble = b"\x00" * 128
    ds.file_meta = FileMetaDataset()
    ds.file_meta.TransferSyntaxUID = ExplicitVRLittleEndian
    ds.file_meta.ImplementationClassUID = PYDICOM_IMPLEMENTATION_UID
    ds.PatientName = "Test^Patient"
    ds.StudyInstanceUID = "1.2.826.0.1.3680043.8.498.1"
    ds._dicom_uid_root = "1.2.840.10008"
    ds._org_uid_root = "1.2.826.0.1.3680043.8.498."
    return ds


def _write_fake_ct_series(ct_dir: Path, z_positions=(0.0, 2.0, 4.0)):
    ct_dir.mkdir(parents=True, exist_ok=True)
    study_uid = "1.2.826.0.1.3680043.8.498.1"
    series_uid = generate_uid()
    for idx, z in enumerate(z_positions, start=1):
        ds = Dataset()
        ds.preamble = b"\x00" * 128
        ds.file_meta = FileMetaDataset()
        ds.file_meta.MediaStorageSOPClassUID = CTImageStorage
        ds.file_meta.MediaStorageSOPInstanceUID = generate_uid()
        ds.file_meta.TransferSyntaxUID = ExplicitVRLittleEndian
        ds.file_meta.ImplementationClassUID = PYDICOM_IMPLEMENTATION_UID

        ds.SOPClassUID = CTImageStorage
        ds.SOPInstanceUID = ds.file_meta.MediaStorageSOPInstanceUID
        ds.StudyInstanceUID = study_uid
        ds.SeriesInstanceUID = series_uid
        ds.Modality = "CT"
        ds.InstanceNumber = idx
        ds.Rows = 4
        ds.Columns = 4
        ds.BitsAllocated = 16
        ds.BitsStored = 16
        ds.HighBit = 15
        ds.PixelRepresentation = 1
        ds.PixelSpacing = [2.0, 2.0]
        ds.ImagePositionPatient = [0.0, 0.0, float(z)]
        ds.PixelData = np.zeros((4, 4), dtype=np.int16).tobytes()
        ds.save_as(str(ct_dir / f"CT_{idx}.dcm"), enforce_file_format=True)


def test_set_output_path_rejects_empty():
    with pytest.raises(ValueError):
        RtStructSvc.set_output_path("")


def test_create_rtstruct_raises_without_ct_files(tmp_path):
    empty_ct = tmp_path / "empty_ct"
    empty_ct.mkdir()
    RtStructSvc.set_output_path(str(tmp_path / "out"))

    with pytest.raises(RuntimeError, match="No CT DICOM files found"):
        RtStructSvc().create_rtstruct_from_cells(
            _make_base_metadata(), str(empty_ct), []
        )


def test_create_rtstruct_from_cells_generates_rois_and_body(tmp_path):
    ct_dir = tmp_path / "ct"
    out_dir = tmp_path / "out"
    _write_fake_ct_series(ct_dir, z_positions=(0.0, 2.0, 4.0))

    RtStructSvc.set_output_path(str(out_dir))
    metadata = _make_base_metadata()

    cells = [
        {
            "label": "Detector_1",
            "halfExtent": [1.0, 1.0, 1.0],
            "referencePoints": [
                [2.0, 2.0, 2.0],
            ],
        },
        {
            "label": "EmptyCell",
            "halfExtent": [1.0, 1.0, 1.0],
            "referencePoints": [],
        },
    ]

    RtStructSvc().create_rtstruct_from_cells(metadata, str(ct_dir), cells)

    out_file = out_dir / "rtstruct.dcm"
    assert out_file.exists()

    ds = pydicom.dcmread(str(out_file))
    assert ds.Modality == "RTSTRUCT"
    assert ds.StructureSetLabel == "CT_Tube"
    assert ds.StructureSetName == "SensitiveCells"

    assert len(ds.StructureSetROISequence) == 3
    assert len(ds.ROIContourSequence) == 3
    assert len(ds.RTROIObservationsSequence) == 3

    roi_names = [roi.ROIName for roi in ds.StructureSetROISequence]
    assert roi_names == ["Detector_1", "EmptyCell", "BODY"]

    det_contour = ds.ROIContourSequence[0].ContourSequence
    assert len(det_contour) == 1
    assert det_contour[0].NumberOfContourPoints == 4
    assert det_contour[0].ContourGeometricType == "CLOSED_PLANAR"
    assert [det_contour[0].ContourData[i] for i in (2, 5, 8, 11)] == [2.0, 2.0, 2.0, 2.0]

    assert len(ds.ROIContourSequence[1].ContourSequence) == 0

    assert len(ds.ROIContourSequence[2].ContourSequence) == 3
    assert ds.RTROIObservationsSequence[0].RTROIInterpretedType == "ORGAN"
    assert ds.RTROIObservationsSequence[2].RTROIInterpretedType == "EXTERNAL"
