import sys
from pathlib import Path

import numpy as np
import pydicom
from pydicom.dataset import Dataset, FileMetaDataset
from pydicom.uid import ExplicitVRLittleEndian, PYDICOM_IMPLEMENTATION_UID

PYTHON_DIR = Path(__file__).resolve().parents[1]

if str(PYTHON_DIR) not in sys.path:
    sys.path.insert(0, str(PYTHON_DIR))

from dicom_rtdose import write_rtdose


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


def test_write_rtdose_creates_valid_dicom(tmp_path):
    output_file = tmp_path / "rtdose.dcm"
    metadata = _make_base_metadata()
    grid_meta = {
        "x_unique": [-5.0, 5.0],
        "y_unique": [-10.0, 0.0, 10.0],
        "z_unique": [0.0, 2.5],
    }
    dose_grid = np.array(
        [
            [[0.0, 1.0], [2.0, 3.0], [4.0, 5.0]],
            [[1.0, 2.0], [3.0, 4.0], [5.0, 10.0]],
        ],
        dtype=float,
    )

    write_rtdose(metadata, grid_meta, dose_grid, str(output_file))

    assert output_file.exists()
    ds = pydicom.dcmread(str(output_file))
    assert ds.Modality == "RTDOSE"
    assert ds.NumberOfFrames == 2
    assert ds.Rows == 3
    assert ds.Columns == 2
    assert list(ds.GridFrameOffsetVector) == [0.0, 2.5]
    assert list(ds.PixelSpacing) == [10.0, 10.0]

    reconstructed = ds.pixel_array * float(ds.DoseGridScaling)
    assert np.allclose(reconstructed, dose_grid, atol=1e-3)