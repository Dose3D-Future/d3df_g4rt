/**
*
* \author B.Rachwal (brachwal@agh.edu.pl), J.Hajduga
* \date 10.08.2020
*
*/

#ifndef Dose3D_DicomSvcSVC_H
#define Dose3D_DicomSvcSVC_H

#include "PatientGeometry.hh"
#include "Types.hh"
#include <pybind11/pybind11.h>
#include <pybind11/embed.h>
#include <pybind11/stl.h>
#include <pybind11/numpy.h>
#include "ControlPoint.hh"

namespace py = pybind11;
using namespace py::literals;

////////////////////////////////////////////////////////////////////////////////
/// 
class ICtSvc {
  public:
      ICtSvc();
      ~ICtSvc();
  
      void set_paths(const std::string& output_path) const;
      void create_ct_series(const py::object& dicom_metadata, const CtTubeConfig& cfg, const std::vector<std::string>& voxel_materials) const;
  
  private:
      class Impl;
      std::unique_ptr<Impl> m_impl;
  };
  
////////////////////////////////////////////////////////////////////////////////
/// 
class IPlan {
  public:
    virtual ControlPointConfig GetControlPointConfig(int controlpointIdx, const std::string& planFile) = 0;
    virtual std::pair<double,double> ReadJawsAperture(const std::string& planFile,const std::string& side,int beamIdx, int controlpointIdx) = 0;
    virtual double ReadJawPossition(const std::string& planFile, const std::string& jawName, int beamIdx, int controlpointIdx) const = 0;
    virtual std::vector<G4double> ReadMlcPositioning(const std::string& planFile, const std::string& side, int beamIdx, int controlpointIdx) = 0;
};

////////////////////////////////////////////////////////////////////////////////
/// 
class IDicomPlan: public IPlan {
  private:
    double ReadJawPossition(const std::string& planFile, const std::string& jawName, int beamIdx, int controlpointIdx) const override;
  public:
    ControlPointConfig GetControlPointConfig(int id, const std::string& planFile) override;
    std::pair<double,double> ReadJawsAperture(const std::string& planFile,const std::string& side,int beamIdx, int controlpointIdx) override;
    std::vector<G4double> ReadMlcPositioning(const std::string& planFile, const std::string& side, int beamIdx, int controlpointIdx) override;
};
////////////////////////////////////////////////////////////////////////////////
/// 
class ICustomPlan : public IPlan {
  private:
    // TODO: "Don't repeat yourself" (DRY)...
    int GetNEvents(const std::string& planFile);
    double GetRotation(const std::string& planFile);
    double ReadJawPossition(const std::string& planFile, const std::string& jawName, int beamIdx, int controlpointIdx) const override;

  public:
    ControlPointConfig GetControlPointConfig(int id, const std::string& planFile) override;
    std::pair<double,double> ReadJawsAperture(const std::string& planFile,const std::string& side,int beamIdx=0, int controlpointIdx=0) override;
    std::vector<G4double> ReadMlcPositioning(const std::string& planFile, const std::string& side, int beamIdx=0, int controlpointIdx=0) override;
};

////////////////////////////////////////////////////////////////////////////////
///
class IRtStructSvc {
  public:
    IRtStructSvc();
    ~IRtStructSvc();
    void set_paths(const std::string& output_path) const;
    void create_rtstruct(const py::object& dicom_metadata,
                         const std::string& ct_series_path,
                         const std::vector<VoxelSetDescriptor>& cells) const;
  private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};
////////////////////////////////////////////////////////////////////////////////
///
class DicomSvc : public Configurable{
  private:
    /// \brief The full path the RT-Plan file
    std::string m_rtplan_file;

    /// \brief Current beam number
    int m_beamId = 0; // temporary fixed

    /// \brief Current control point number
    int m_controlPointId = 0; // temporary fixed

    ///
    int m_rt_plan_n_beams = 0;
    std::vector<int> m_rtplan_beam_n_control_points;

    ///
    DicomSvc();

    ///
    ~DicomSvc() = default;

    /// Delete the copy and move constructors
    DicomSvc(const DicomSvc &) = delete;
    DicomSvc &operator=(const DicomSvc &) = delete;
    DicomSvc(DicomSvc &&) = delete;
    DicomSvc &operator=(DicomSvc &&) = delete;

    ///
    IRtStructSvc m_rtstruct_svc;
    ///
    ICtSvc m_ct_svc;

    ///
    py::object m_dicom_metadata = py::none();

    ///
    std::unique_ptr<IPlan> m_plan;

    ///
    void InitDicomMetadata();

    ///
    void Configure() override;

    ///
    void DefaultConfig(const std::string &unit) override;
  public:
    ///\brief Static method to get instance of this singleton object.
    static DicomSvc* GetInstance();

    ///
    void Initialize(const std::string& planFileType);

    ///
    void SetPlanFile(const std::string& plan_file);

     ///
    bool Initialized() const { return m_plan.get() ? true : false; }

    IPlan* GetPlan() const {
      return m_plan.get();
    }

    ///\brief  Describe me.
    double GetRTPlanAngle(int current_beam, int current_controlpoint) const;

    ///\brief  Describe me.
    double GetRTPlanDose(int current_beam, int current_controlpoint) const;

    ///\brief  Describe me.
    unsigned GetRTPlanNumberOfBeams(const std::string& planFile) const;

    ///\brief  Sum of the control points for a given beam number
    unsigned GetRTPlanNumberOfControlPoints(const std::string& planFile,unsigned beamNumber) const;

    ///
    unsigned GetTotalNumberOfControlPoints() const;

    ///
    py::object GetMetadata() const { return m_dicom_metadata; }

    ///
    void ExportPatientToCT(const CtTubeConfig& cfg, const std::vector<std::string>& voxel_materials,const std::string& output_path) const;

    ///
    void ExportVoxelSetToRTStruct(const std::string& ct_series_path, 
                               const std::vector<VoxelSetDescriptor>& cells,                         
                               const std::string& output_path) const;
    ///
    static ControlPointConfig GetControlPointConfig(int id, const std::string& planFile);

    ///
    static double GetHounsfieldScaleValue(const std::string& materialName, bool normalized = false);
};

#endif  // Dose3D_DicomSvcSVC_H
