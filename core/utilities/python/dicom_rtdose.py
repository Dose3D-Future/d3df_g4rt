import copy
import pydicom
import numpy as np
from pydicom.dataset import Dataset, FileMetaDataset
from pydicom.uid import UID, ExplicitVRLittleEndian, generate_uid
from pydicom.sequence import Sequence

def _spacing_from_axis(axis, default=1.0):
    axis = np.asarray(axis, dtype=np.float64)
    return float(np.median(np.diff(axis))) if axis.size > 1 else float(default)

def write_rtdose(dicom_metadata: Dataset, grid_meta: dict, dose_grid, output_file): #new
    """
    Create RTdose file.
    """
    dose_arr = np.asarray(dose_grid, dtype=np.float64).copy()

    x_u = np.asarray(grid_meta["x_unique"], dtype=np.float64)
    y_u = np.asarray(grid_meta["y_unique"], dtype=np.float64)
    z_u = np.asarray(grid_meta["z_unique"], dtype=np.float64)

    dx = _spacing_from_axis(x_u, 1.0)
    dy = _spacing_from_axis(y_u, 1.0)
    dz = _spacing_from_axis(z_u, 1.0)
    offset_x = 0.5 * dx
    offset_y = 0.5 * dy
    offset_z = 0.5 * dz
    x_centers = x_u + offset_x
    y_centers = y_u + offset_y
    z_centers = z_u + offset_z
    
    dose_arr = np.transpose(dose_arr, (1, 0, 2))
    stack_axis = y_centers
    row_spacing, col_spacing = abs(dz), abs(dx)
    slice_thickness = abs(dy)
    ipp = [float(x_centers[0]), float(z_centers[0]), float(y_centers[0])]

    number_of_frames, rows, columns = dose_arr.shape
    
    ds = copy.deepcopy(dicom_metadata)

    # --- File Meta Information ---
    file_meta = FileMetaDataset()
    file_meta.MediaStorageSOPClassUID = UID(dicom_metadata._dicom_uid_root + ".5.1.4.1.1.481.2")  # RT Dose Storage
    file_meta.MediaStorageSOPInstanceUID = generate_uid()
    file_meta.TransferSyntaxUID = ExplicitVRLittleEndian

    # Przepisanie ImplementationClassUID z bazy lub pydicom domyślny
    if hasattr(dicom_metadata, "file_meta") and hasattr(dicom_metadata.file_meta, "ImplementationClassUID"):
        file_meta.ImplementationClassUID = dicom_metadata.file_meta.ImplementationClassUID
    else:
        file_meta.ImplementationClassUID = pydicom.uid.PYDICOM_IMPLEMENTATION_UID

    ds.file_meta = file_meta
    ds.is_little_endian = True
    ds.is_implicit_VR = False

    # --- SOP Instance / Class ---
    ds.SOPClassUID = file_meta.MediaStorageSOPClassUID
    ds.SOPInstanceUID = file_meta.MediaStorageSOPInstanceUID

    # --- RTDose Specific Attributes ---
    ds.Modality = 'RTDOSE'
    ds.DoseUnits = 'GY'
    ds.Rows = rows
    ds.Columns = columns
    ds.NumberOfFrames = number_of_frames

    max_dose = float(np.max(dose_arr)) if dose_arr.size else 0.0
    if max_dose > 0.0:
        ds.DoseGridScaling = f"{max_dose / 65535:.8e}"
        scaled_dose = np.clip(np.round((dose_arr / max_dose) * 65535.0), 0, 65535).astype(np.uint16)
    else:
        ds.DoseGridScaling = f"{1.0 / 65535:.8e}"
        scaled_dose = np.zeros(dose_arr.shape, dtype=np.uint16)

    ds.BitsAllocated = 16
    ds.BitsStored = 16
    ds.HighBit = 15
    ds.PixelRepresentation = 0

    z0 = float(stack_axis[0])
    ds.ImagePositionPatient = ipp
    ds.GridFrameOffsetVector = [float(v) - z0 for v in stack_axis]
    ds.PixelSpacing = [row_spacing, col_spacing]
    ds.SliceThickness = slice_thickness
    ds.ImageOrientationPatient = [1.0, 0.0, 0.0, 0.0, 1.0, 0.0]

    ds.PixelData = scaled_dose.astype(np.uint16).tobytes()

    # -- Series Information --
    study_prefix = getattr(ds, "StudyInstanceUID", None)
    ds.SeriesInstanceUID = generate_uid()
    ds.SeriesNumber = '2'
    ds.SamplesPerPixel = 1
    ds.PhotometricInterpretation = "MONOCHROME2"
    ds.FrameIncrementPointer = (0x3004, 0x000C)

    # Reference to RT_Plan (TODO: connect to correct one)
    referenced_rt_plan = Dataset()
    referenced_rt_plan.ReferencedSOPClassUID = dicom_metadata._dicom_uid_root + ".5.1.4.1.1.481.5"
    referenced_rt_plan.ReferencedSOPInstanceUID = "1.2.3.4.5.6.7.8.9.0"
    ds.ReferencedRTPlanSequence = Sequence([referenced_rt_plan])

    ds.DoseSummationType = 'PLAN'
    ds.DoseType = 'PHYSICAL'

    print("===== Saved to file =====")
    ds.save_as(output_file, enforce_file_format=True)
