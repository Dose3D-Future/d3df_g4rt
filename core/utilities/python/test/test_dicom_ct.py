import sys
from pathlib import Path

import numpy as np
import pydicom
from pydicom.dataset import Dataset, FileMetaDataset
from pydicom.uid import ExplicitVRLittleEndian, PYDICOM_IMPLEMENTATION_UID

PYTHON_DIR = Path(__file__).resolve().parents[1]
DATA_DIR = Path(__file__).resolve().parents[4] / "data"

if str(PYTHON_DIR) not in sys.path:
    sys.path.insert(0, str(PYTHON_DIR))

from dicom_ct import CtSvc


def _make_base_metadata() -> Dataset:
    ds = Dataset()
    ds.preamble = b"\x00" * 128
    ds.file_meta = FileMetaDataset()
    ds.file_meta.TransferSyntaxUID = ExplicitVRLittleEndian
    ds.file_meta.ImplementationClassUID = PYDICOM_IMPLEMENTATION_UID
    ds.PatientName = "Test^Patient"
    ds.StudyInstanceUID = "1.2.826.0.1.3680043.8.498.997.1"
    ds._dicom_uid_root = "1.2.840.10008"
    ds._org_uid_root = "1.2.826.0.1.3680043.8.498.997."
    return ds


def test_create_ct_series_writes_slices_with_correct_hu_and_geometry(tmp_path):
    metadata = _make_base_metadata()
    CtSvc.set_project_path(str(DATA_DIR))
    CtSvc.set_output_path(str(tmp_path))

    cfg = {
        "initX": -2.0,
        "initY": -2.0,
        "initZ": -2.0,
        "xRes": 2,
        "yRes": 2,
        "zRes": 2,
        "sizeX": 2.0,
        "sizeY": 2.0,
        "sizeZ": 2.0,
        "windowPreset": "d3df",
    }
    voxel_materials = [
        "G4_WATER", "G4_WATER", "PLA", "PLA",
        "G4_WATER", "RW3", "PLA", "Usr_G4AIR20C",
    ]

    CtSvc().create_ct_series(metadata, cfg, voxel_materials)

    slice_1 = tmp_path / "CT_1.dcm"
    slice_2 = tmp_path / "CT_2.dcm"
    assert slice_1.exists()
    assert slice_2.exists()

    ds1 = pydicom.dcmread(str(slice_1))
    ds2 = pydicom.dcmread(str(slice_2))

    assert ds1.Modality == "CT"
    assert (ds1.Rows, ds1.Columns) == (2, 2)
    assert ds1.InstanceNumber == 1
    assert ds2.InstanceNumber == 2
    assert float(ds1.WindowCenter) == 125.0
    assert float(ds1.WindowWidth) == 600.0

    assert float(ds1.SliceThickness) == 2.0
    assert [float(v) for v in ds1.PixelSpacing] == [2.0, 2.0]
    assert float(ds1.SliceLocation) == -1.0
    assert float(ds2.SliceLocation) == 1.0
    assert [float(v) for v in ds1.ImagePositionPatient] == [-1.0, -1.0, -1.0]
    assert [float(v) for v in ds2.ImagePositionPatient] == [-1.0, -1.0, 1.0]

    expected_slice_1 = np.array([[0, 142], [0, 142]], dtype=np.int16)
    expected_slice_2 = np.array([[0, 142], [6, -995]], dtype=np.int16)
    assert np.array_equal(ds1.pixel_array, expected_slice_1)
    assert np.array_equal(ds2.pixel_array, expected_slice_2)
