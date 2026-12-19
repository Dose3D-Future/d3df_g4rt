import json
import sys
from pathlib import Path

import pytest

PYTHON_DIR = Path(__file__).resolve().parents[1]

if str(PYTHON_DIR) not in sys.path:
    sys.path.insert(0, str(PYTHON_DIR))

from init_dicom_metadata import generate_base_metadata


def _write_template(tmp_path: Path) -> Path:
    template = {
        "Dicom_UID_Root": "1.2.840.10008",
        "Organization_UID": "1.2.826.0.1.3680043.8.498.997",
        "Patient": {
            "PatientName": "_PATIENT_GEOMETRY_TYPE_",
            "PatientID": "_PATIENT_ID_HASH_",
            "PatientBirthDate": "20000101",
            "PatientSex": "O",
        },
        "Equipment": {
            "Manufacturer": "WFiIS_AGH",
            "ManufacturerModelName": "G4RT",
            "SoftwareVersions": "_G4RT_VERSION_",
            "InstitutionName": "AGH WFiIS D3DF",
            "InstitutionAddress": "Kraków",
            "OperatorsName": "D3DF_Operator",
        },
        "Study": {
            "StudyID": "_JOB_NAME_HASH_",
            "StudyDescription": "_STUDY_DESCRIPTION_",
            "ReferringPhysicianName": "D3DF_Operator",
            "AccessionNumber": "_JOB_NAME_HASH_",
            "StudyTime": "_STUDY_TIME_",
            "StudyDate": "_STUDY_DATE_",
            "StudyInstanceUID": "_ORGANIZATION_UID_._SUFFIX_",
        },
        "FrameOfReference": {
            "FrameOfReferenceUID": "_DICOM_UID_ROOT_.15.1.1",
            "PositionReferenceIndicator": "XZ",
            "PatientPosition": "HFS",
        },
        "Series": {
            "SeriesNumber": 2,
            "SeriesInstanceUID": "_ORGANIZATION_UID_._SERIES_SUFFIX_",
        },
        "FileMetaInformation": {
            "TransferSyntaxUID": "_DICOM_UID_ROOT_.1.2.1",
            "ImplementationClassUID": "_ORGANIZATION_UID_",
            "ImplementationVersionName": "pydicom 3.0.1",
            "SourceApplicationEntityTitle": "D3DF",
        },
    }
    template_path = tmp_path / "metadata.json"
    template_path.write_text(json.dumps(template), encoding="utf-8")
    return template_path


def test_generate_base_metadata_populates_fields_and_uids(tmp_path):
    template_path = _write_template(tmp_path)

    ds = generate_base_metadata(
        patient_metadata_path=str(template_path),
        patient_name="WaterPhantom",
        patient_id_hash="pid123",
        app_version="0.9.0",
        job_name_hash="job456",
        patient_description="Unit test study",
    )

    assert str(ds.PatientName) == "WaterPhantom"
    assert ds.PatientID == "pid123"
    assert ds.StudyID == "job456"
    assert ds.AccessionNumber == "job456"
    assert ds.StudyDescription == "Unit test study"
    assert ds.SoftwareVersions == "0.9.0"
    assert ds.FrameOfReferenceUID == "1.2.840.10008.15.1.1"
    assert ds.file_meta.TransferSyntaxUID == "1.2.840.10008.1.2.1"
    assert ds.file_meta.ImplementationClassUID == "1.2.826.0.1.3680043.8.498.997"
    assert str(ds.StudyInstanceUID).startswith("1.2.826.0.1.3680043.8.498.997.")
    assert str(ds.SeriesInstanceUID).startswith("1.2.826.0.1.3680043.8.498.997.")
    assert ds._dicom_uid_root == "1.2.840.10008"
    assert ds._org_uid_root == "1.2.826.0.1.3680043.8.498.997."


def test_generate_base_metadata_raises_on_vr_length_exceeded(tmp_path):
    template_path = _write_template(tmp_path)

    # StudyID / AccessionNumber ma VR=SH (limit 16 znaków)
    with pytest.raises(ValueError, match="StudyID"):
        generate_base_metadata(
            patient_metadata_path=str(template_path),
            patient_name="WaterPhantom",
            patient_id_hash="pid123",
            app_version="0.9.0",
            job_name_hash="x" * 17,
        )
