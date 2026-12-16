import copy
import datetime
import glob
import os
from pathlib import Path
import pydicom
import pydicom.uid
from pydicom.dataset import Dataset
from pydicom.uid import ImplicitVRLittleEndian, RTStructureSetStorage


class RtStructSvc:
    __output_path = None
    __project_path = None

    def __init__(self, label="RTSTRUCT_"):
        print("Initializing RT-Struct generator.")
        self.__label = label

    @classmethod
    def set_output_path(cls, output_path):
        if not output_path:
            raise ValueError("output_path cannot be empty")
        path = Path(output_path)
        path.mkdir(parents=True, exist_ok=True)
        cls.__output_path = str(path)
        print(f"RT-Struct Output was set to: {cls.__output_path}")

    @classmethod
    def set_project_path(cls, project_path):
        path = Path(project_path)
        path.mkdir(parents=True, exist_ok=True)
        cls.__project_path = str(path)
        print(f"RT-Struct Project root was set to: {cls.__project_path}")
        
    def create_rtstruct_from_cells(self, dicom_metadata: Dataset, ct_series_path: str, cells_list: list):
        print("Starting RT-Struct creation...")

        ct_files = glob.glob(os.path.join(ct_series_path, "*.dcm"))
        if not ct_files:
            raise RuntimeError(f"No CT DICOM files found in path: {ct_series_path}")
        
        ct_datasets = [pydicom.dcmread(f) for f in ct_files]
        ct_datasets.sort(
            key=lambda ds: (
                float(ds.ImagePositionPatient[2])
                if hasattr(ds, "ImagePositionPatient")
                else int(getattr(ds, "InstanceNumber", 0))
            )
        )
        
        ref_ct = ct_datasets[0]

        # file Metadata
        out_full_path = os.path.join(self.__output_path, "rtstruct.dcm")
        ds = copy.deepcopy(dicom_metadata)
        uid_prefix = dicom_metadata._org_uid_root
        dicom_uid_root = dicom_metadata._dicom_uid_root

        ds.file_meta.MediaStorageSOPClassUID = RTStructureSetStorage
        ds.file_meta.MediaStorageSOPInstanceUID = pydicom.uid.generate_uid(prefix=uid_prefix)
        ds.file_meta.TransferSyntaxUID = ImplicitVRLittleEndian

        ds.StudyInstanceUID = getattr(ref_ct, "StudyInstanceUID", ds.StudyInstanceUID)
        ds.SeriesInstanceUID = pydicom.uid.generate_uid(prefix=uid_prefix)
        ds.SOPClassUID = ds.file_meta.MediaStorageSOPClassUID
        ds.SOPInstanceUID = ds.file_meta.MediaStorageSOPInstanceUID
        ds.Modality = "RTSTRUCT"
        ds.StructureSetLabel = "CT_Tube"
        ds.StructureSetName = "SensitiveCells"

        now = datetime.datetime.now()
        ds.StructureSetDate = now.strftime("%Y%m%d")
        ds.StructureSetTime = now.strftime("%H%M%S")

        # Reference to CT
        ref_fo_r = Dataset()
        ref_fo_r.FrameOfReferenceUID = getattr(
            ref_ct,
            "FrameOfReferenceUID",
            getattr(ds, "FrameOfReferenceUID", f"{dicom_uid_root}.15.1.1"),
        )
        rt_ref_study = Dataset()
        rt_ref_study.ReferencedSOPClassUID = f"{dicom_uid_root}.3.1.2.3.1"
        rt_ref_study.ReferencedSOPInstanceUID = ds.StudyInstanceUID
        rt_ref_series = Dataset()
        rt_ref_series.SeriesInstanceUID = ref_ct.SeriesInstanceUID
        contour_image_seq = []
        for ct in ct_datasets:
            img_item = Dataset()
            img_item.ReferencedSOPClassUID = ct.SOPClassUID
            img_item.ReferencedSOPInstanceUID = ct.SOPInstanceUID
            contour_image_seq.append(img_item)
        rt_ref_series.ContourImageSequence = contour_image_seq
        rt_ref_study.RTReferencedSeriesSequence = [rt_ref_series]

        ref_fo_r.RTReferencedStudySequence = [rt_ref_study]
        ds.ReferencedFrameOfReferenceSequence = [ref_fo_r]

        # Cells
        ds.StructureSetROISequence = []
        ds.ROIContourSequence = []
        ds.RTROIObservationsSequence = []
        colors = [
            [255, 0, 0], [0, 255, 0], [0, 0, 255],
            [255, 255, 0], [255, 0, 255], [0, 255, 255],
            [255, 128, 0], [128, 0, 255]
        ]

        print(f"Processing {len(cells_list)} cells into RT-Struct...")
        for idx, cell in enumerate(cells_list, start=1):
            label = cell["label"]

            # note Map C++(XYZ) coordinates to DICOM(XZY), 
            dx, dz, dy = cell["halfExtent"]
            voxel_centers = cell["referencePoints"]

            ss_roi = Dataset()
            ss_roi.ROINumber = idx
            ss_roi.ReferencedFrameOfReferenceUID = ref_fo_r.FrameOfReferenceUID
            ss_roi.ROIName = label
            ss_roi.ROIGenerationAlgorithm = "AUTOMATIC"
            ds.StructureSetROISequence.append(ss_roi)

            roi_contour = Dataset()
            roi_contour.ReferencedROINumber = idx
            roi_contour.ROIDisplayColor = colors[(idx - 1) % len(colors)]
            roi_contour.ContourSequence = []

            if voxel_centers:
                min_cx = max_cx = voxel_centers[0][0]
                min_cz = max_cz = voxel_centers[0][1]
                min_cy = max_cy = voxel_centers[0][2]
                for pt in voxel_centers[1:]:
                    if pt[0] < min_cx:
                        min_cx = pt[0]
                    elif pt[0] > max_cx:
                        max_cx = pt[0]
                    if pt[1] < min_cz:
                        min_cz = pt[1]
                    elif pt[1] > max_cz:
                        max_cz = pt[1]
                    if pt[2] < min_cy:
                        min_cy = pt[2]
                    elif pt[2] > max_cy:
                        max_cy = pt[2]

                x_min = min_cx - dx
                x_max = max_cx + dx
                y_min = min_cy - dy
                y_max = max_cy + dy
                z_min = min_cz - dz
                z_max = max_cz + dz

                for ct in ct_datasets:
                    slice_z = float(ct.ImagePositionPatient[2])
                    if not (z_min <= slice_z <= z_max):
                        continue

                    c_item = Dataset()
                    c_item.ContourGeometricType = "CLOSED_PLANAR"
                    c_item.ContourData = [
                        x_min, y_min, slice_z,
                        x_max, y_min, slice_z,
                        x_max, y_max, slice_z,
                        x_min, y_max, slice_z
                    ]
                    c_item.NumberOfContourPoints = 4

                    ref_slice = Dataset()
                    ref_slice.ReferencedSOPClassUID = ct.SOPClassUID
                    ref_slice.ReferencedSOPInstanceUID = ct.SOPInstanceUID
                    c_item.ContourImageSequence = [ref_slice]

                    roi_contour.ContourSequence.append(c_item)

            ds.ROIContourSequence.append(roi_contour)

            # Observation of ROI
            obs = Dataset()
            obs.ObservationNumber = idx
            obs.ReferencedROINumber = idx
            obs.RTROIInterpretedType = "ORGAN"
            obs.ROIInterpreter = ""
            ds.RTROIObservationsSequence.append(obs)

        # External ROI covering the full CT simulation volume
        ext_roi_num = len(cells_list) + 1
        ext_ss_roi = Dataset()
        ext_ss_roi.ROINumber = ext_roi_num
        ext_ss_roi.ReferencedFrameOfReferenceUID = ref_fo_r.FrameOfReferenceUID
        ext_ss_roi.ROIName = "BODY"
        ext_ss_roi.ROIGenerationAlgorithm = "AUTOMATIC"
        ds.StructureSetROISequence.append(ext_ss_roi)

        ext_roi_contour = Dataset()
        ext_roi_contour.ReferencedROINumber = ext_roi_num
        ext_roi_contour.ROIDisplayColor = [255, 255, 255]
        ext_roi_contour.ContourSequence = []

        for ct in ct_datasets:
            pos = [float(x) for x in ct.ImagePositionPatient]
            row_spacing, col_spacing = [float(s) for s in ct.PixelSpacing]
            n_rows = int(ct.Rows)
            n_cols = int(ct.Columns)
            slice_z = pos[2]

            x_min = pos[0] - col_spacing / 2.0
            x_max = pos[0] + (n_cols - 0.5) * col_spacing
            y_min = pos[1] - row_spacing / 2.0
            y_max = pos[1] + (n_rows - 0.5) * row_spacing

            c_item = Dataset()
            c_item.ContourGeometricType = "CLOSED_PLANAR"
            c_item.ContourData = [
                x_min, y_min, slice_z,
                x_max, y_min, slice_z,
                x_max, y_max, slice_z,
                x_min, y_max, slice_z
            ]
            c_item.NumberOfContourPoints = 4

            ref_slice = Dataset()
            ref_slice.ReferencedSOPClassUID = ct.SOPClassUID
            ref_slice.ReferencedSOPInstanceUID = ct.SOPInstanceUID
            c_item.ContourImageSequence = [ref_slice]

            ext_roi_contour.ContourSequence.append(c_item)

        ds.ROIContourSequence.append(ext_roi_contour)

        ext_obs = Dataset()
        ext_obs.ObservationNumber = ext_roi_num
        ext_obs.ReferencedROINumber = ext_roi_num
        ext_obs.RTROIInterpretedType = "EXTERNAL"
        ext_obs.ROIInterpreter = ""
        ds.RTROIObservationsSequence.append(ext_obs)

        ds.is_little_endian = True
        ds.is_implicit_VR = True
        pydicom.dataset.validate_file_meta(ds.file_meta, enforce_standard=True)
        ds.save_as(out_full_path, write_like_original=False)
        print(f"Successfully saved RT-Struct to: {out_full_path}")
