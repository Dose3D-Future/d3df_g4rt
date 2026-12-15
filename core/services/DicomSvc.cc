#include "DicomSvc.hh"
#include "ConfigSvc.hh"
#include "RunSvc.hh"
#include "Services.hh"
#include "Configurable.hh"
#include "PatientGeometry.hh"
#include "WorldConstruction.hh"

#include <pybind11/cast.h>
#include <pybind11/embed.h>
#include <pybind11/stl.h>
#include <pybind11/numpy.h>

#include <string>
#include <sstream>
#include <iomanip>
#include <fmt/format.h>

namespace py = pybind11;
using namespace py::literals;


namespace {
    constexpr uint64_t reproducible_hash(const std::string& text) {
        uint64_t hash = 0xcbf29ce484222325ULL;
        for (char c : text) {
            hash ^= static_cast<uint8_t>(c);
            hash *= 0x100000001b3ULL;
        }
        return hash;
    }

    template <std::size_t Size = 16>
    std::string hash_char(const std::string& input) {
        return fmt::format("{:0{}x}", reproducible_hash(input), Size);
    }
}
class ICtSvc::Impl {
  public:
      Impl()
          : m_py_dicom_ct(py::reinterpret_borrow<py::object>(
                py::module::import("dicom_ct").attr("CtSvc")().ptr()))
      {}
  
      ~Impl() {
          m_py_dicom_ct.release();
      }
  
      void set_paths(const std::string& output_path) const {
          m_py_dicom_ct.attr("set_output_path")(output_path);
          m_py_dicom_ct.attr("set_project_path")(PROJECT_DATA_PATH);
      }
  
      void create_ct_series(const py::object& dicom_metadata,const CtTubeConfig& cfg, const std::vector<std::string>& voxel_materials) const {
              py::dict py_cfg;
              py_cfg["name"]  = cfg.name;
              py_cfg["xRes"]  = cfg.xRes;
              py_cfg["yRes"]  = cfg.yRes;
              py_cfg["zRes"]  = cfg.zRes;
              py_cfg["initX"] = cfg.initX;
              py_cfg["initY"] = cfg.initY;
              py_cfg["initZ"] = cfg.initZ;
              py_cfg["sizeX"] = cfg.sizeX;
              py_cfg["sizeY"] = cfg.sizeY;
              py_cfg["sizeZ"] = cfg.sizeZ;
              py_cfg["windowPreset"] = Service<ConfigSvc>()->GetValue<std::string>("DicomSvc", "WindowPreset");

              m_py_dicom_ct.attr("create_ct_series")(dicom_metadata, py_cfg, voxel_materials);
          }
  
  private:
      py::object m_py_dicom_ct;
  };
  

  ICtSvc::ICtSvc()
    : m_impl(std::make_unique<Impl>())
{}

ICtSvc::~ICtSvc() = default;

void ICtSvc::set_paths(const std::string& output_path) const {
    m_impl->set_paths(output_path);
}

void ICtSvc::create_ct_series(const py::object& dicom_metadata,const CtTubeConfig& cfg, const std::vector<std::string>& voxel_materials) const {
    m_impl->create_ct_series(dicom_metadata, cfg, voxel_materials);
}

////////////////////////////////////////////////////////////////////////////////
///
DicomSvc::DicomSvc(): Configurable("DicomSvc"){
  Configure();
}

////////////////////////////////////////////////////////////////////////////////
///
void DicomSvc::Initialize(const std::string& planFileType){
  LOGSVC_INFO("DcmSvc","DicomSvc initalization...");
  if(planFileType == "dat")
    m_plan = std::make_unique<ICustomPlan>();
  else if(planFileType == "dcm")
    m_plan = std::make_unique<IDicomPlan>();
  else {
    G4String msg = "Unknown plan file extension: " + planFileType + "Supported: .dat, .dcm";
    LOGSVC_FATAL("DcmSvc",msg.data());
    G4Exception("DicomSvc", "Initialize", FatalErrorInArgument, msg);
  }

  InitDicomMetadata();
}

////////////////////////////////////////////////////////////////////////////////
///
void DicomSvc::InitDicomMetadata(){
    std::string patient_metadata_json_path =  Service<ConfigSvc>()->GetValue<std::string>("RunSvc", "PatientMetadataFile");
    if (!svc::checkIfFileExist(patient_metadata_json_path)) {
        FATAL_GEO("PatientMetadataFile file not exist at {}", patient_metadata_json_path);
        exit(1);
    }
    
    std::string app_version = std::string(G4RT_VERSION);
    std::string patient_name = Service<ConfigSvc>()->GetValue<std::string>("PatientGeometry", "Type");
    std::string job_name = RunSvc::GetJobNameLabel();
    std::string job_name_hash = hash_char<16>(job_name);

    std::string patient_description = Service<ConfigSvc>()->GetValue<std::string>("RunSvc", "StudyDescription");

    std::ostringstream oss;
    CtTubeConfig geometry_config = Service<PatientGeometry>()->GetCtConfig();
    oss << std::setprecision(10) 
            << geometry_config.name << "|"
            << geometry_config.sizeX << "|" << geometry_config.sizeY << "|" << geometry_config.sizeZ << "|"
            << geometry_config.envX << "|"  << geometry_config.envY << "|"  << geometry_config.envZ << "|"
            << geometry_config.initX << "|" << geometry_config.initY << "|" << geometry_config.initZ << "|"
            << geometry_config.xRes << "|"  << geometry_config.yRes << "|"  << geometry_config.zRes;

    std::string patient_id_hash = hash_char<16>(oss.str());

    try {
        py::module_ dicom_mod = py::module_::import("init_dicom_metadata");
        

        m_dicom_metadata = dicom_mod.attr("generate_base_metadata")(
            patient_metadata_json_path, 
            patient_name, 
            patient_id_hash, 
            app_version,
            job_name_hash,
            patient_description
        );

    } catch (const py::error_already_set& e) {
        throw std::runtime_error(std::string("Unable to initialize Patient Metadata: ") + e.what());
    }
}


void DicomSvc::SetPlanFile(const std::string& plan_file){
  m_rtplan_file = plan_file;
  Initialize(svc::getFileExtenstion(m_rtplan_file));
}

////////////////////////////////////////////////////////////////////////////////
///
unsigned DicomSvc::GetTotalNumberOfControlPoints() const {
  return std::accumulate(m_rtplan_beam_n_control_points.begin(), m_rtplan_beam_n_control_points.end(), 0);
}

////////////////////////////////////////////////////////////////////////////////
///
DicomSvc *DicomSvc::GetInstance() {
  static DicomSvc instance;
  return &instance;
}

////////////////////////////////////////////////////////////////////////////////
///
double IDicomPlan::ReadJawPossition(const std::string& planFile, const std::string& jawName, int beamIdx, int controlpointIdx) const{
  LOGSVC_INFO("DcmSvc","Reading the Jaws configuration from {}",planFile);
  LOGSVC_INFO("DcmSvc","JawName: {}, beamIdx: {}, controlpointIdx: {}",jawName,beamIdx,controlpointIdx);
  if(jawName!="X1" && jawName!="X2" && jawName!="Y1" && jawName!="Y2")
    G4Exception("IDicomPlan", "GetJawPossition", FatalErrorInArgument, "Wrong jaw name input given!");

  auto rtplanJawsReader = py::module::import("dicom_rtplan_jaws");
  int jawIdx = 0; // X1
  if (jawName == "X2") jawIdx = 1;
  else if (jawName == "Y1") jawIdx = 2;
  else if (jawName == "Y2") jawIdx = 3;
  return rtplanJawsReader.attr("return_position")(planFile, beamIdx, controlpointIdx, jawIdx).cast<double>();
}

////////////////////////////////////////////////////////////////////////////////
///
std::pair<double,double> IDicomPlan::ReadJawsAperture(const std::string& planFile,const std::string& side,int beamIdx, int controlpointIdx){
  if(side=="X"){
    auto x1 = ReadJawPossition(planFile,"X1",beamIdx,controlpointIdx);
    auto x2 = ReadJawPossition(planFile,"X2",beamIdx,controlpointIdx);
    return std::make_pair(x1,x2);
  }else if(side=="Y"){
    auto y1 = ReadJawPossition(planFile,"Y1",beamIdx,controlpointIdx);
    auto y2 = ReadJawPossition(planFile,"Y2",beamIdx,controlpointIdx);
    return std::make_pair(y1,y2);
  }
}

////////////////////////////////////////////////////////////////////////////////
///
std::vector<G4double> IDicomPlan::ReadMlcPositioning(const std::string& planFile, const std::string& side, int beamIdx, int controlpointIdx){
  LOGSVC_INFO("DcmSvc","Reading the MLC configuration from {}",planFile);
  LOGSVC_INFO("DcmSvc","Side: {}, beamIdx: {}, controlpointIdx: {}",side,beamIdx,controlpointIdx);
  if(side!="Y1" && side!="Y2")
    G4Exception("IDicomPlan", "GetMlcPositioning", FatalErrorInArgument, "Wrong input side given!");
  std::vector<G4double> mlcPositioning;
  auto rtplanMlcReader = py::module::import("dicom_rtplan_mlc");
  auto leaves_counter = rtplanMlcReader.attr("return_number_of_leaves")(planFile);
  const int number_of_leaves = leaves_counter.cast<int>();
  auto leavesPositions = rtplanMlcReader.attr("return_possition")(planFile, side, beamIdx, controlpointIdx, number_of_leaves).cast<py::array_t<double>>();
  py::buffer_info acceser = leavesPositions.request();
  double *accesableLeavesPositions = (double *) acceser.ptr;
  for (int i = 0; i < acceser.size; i++) {
    mlcPositioning.emplace_back(accesableLeavesPositions[i]);
  }
  return std::move(mlcPositioning);
}

////////////////////////////////////////////////////////////////////////////////
///
double ICustomPlan::ReadJawPossition(const std::string& planFile, const std::string& jawName, int beamIdx, int controlpointIdx) const{
  std::ifstream file(planFile);
  if (!file.is_open()) {
    G4String msg = "Could not open file: " + planFile;
    LOGSVC_FATAL("DcmSvc",msg.data());
    G4Exception("ICustomPlan", "GetMlcPositioning", FatalErrorInArgument, msg);
  }
  auto findJawHeader = [&file]() -> int {
    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        ++lineNumber;
        if (line.find("Jaws") != std::string::npos) {
            return lineNumber;
        }
    }
    return -1; // Return -1 if "Jaws" not found
  };

  auto jaw_header = findJawHeader();
  if (jaw_header<0){
    G4String msg = "Could find Jaws header in file: " + planFile;
    LOGSVC_FATAL("DcmSvc",msg.data());
    G4Exception("ICustomPlan", "ReadJawPossition", FatalErrorInArgument, msg); 
  }
  std::string line;
  std::string x1,x2,y1,y2;
  while (std::getline(file, line)) {
    std::istringstream iss(line);
    if (std::getline(iss, x1, ',') 
        && std::getline(iss, x2, ',') 
        && std::getline(iss, y1, ',')
        && std::getline(iss, y2, ',') ) {
      break;
    } else {
      G4String msg = "Could not parse line: " + line;
      LOGSVC_FATAL("DcmSvc",msg.data());
      G4Exception("ICustomPlan", "ReadJawPossition", FatalErrorInArgument, msg);
    }
  }
  file.close();
  if(jawName=="X1"){
    return std::stod(x1);
  } else if(jawName=="X2"){
    return std::stod(x2);
  } else if(jawName=="Y1"){
    return std::stod(y1);
  } else if(jawName=="Y2"){
    return std::stod(y2);
  }
  return 0.;
}
////////////////////////////////////////////////////////////////////////////////
///
std::pair<double,double> ICustomPlan::ReadJawsAperture(const std::string& planFile,const std::string& side,int beamIdx, int controlpointIdx){
  std::pair<double,double> jawsSideAperture;
  if(side=="X"){
    auto x1 = ReadJawPossition(planFile,"X1",beamIdx,controlpointIdx);
    auto x2 = ReadJawPossition(planFile,"X2",beamIdx,controlpointIdx);
    LOGSVC_INFO("DcmSvc","JAWS:: X1={} mm, X2={} mm",x1,x2);
    jawsSideAperture = std::make_pair(x1,x2);
  } else if(side=="Y"){
    auto y1 = ReadJawPossition(planFile,"Y1",beamIdx,controlpointIdx);
    auto y2 = ReadJawPossition(planFile,"Y2",beamIdx,controlpointIdx);
    LOGSVC_INFO("DcmSvc","JAWS:: Y1={} mm, Y2={} mm",y1,y2);
    jawsSideAperture = std::make_pair(y1,y2);
  } else {
      LOGSVC_ERROR("DcmSvc","ICustomPlan::ReadJawsAperture: Unknown side: {}", side);
      std::exit(EXIT_FAILURE);
  }
  return std::move(jawsSideAperture);
}

////////////////////////////////////////////////////////////////////////////////
///
std::vector<G4double> ICustomPlan::ReadMlcPositioning(const std::string& planFile, const std::string& side, int beamIdx, int controlpointIdx){
  
  LOGSVC_INFO("DcmSvc","Reading the MLC {} side configuration from {}",side,planFile);
  if(side!="Y1" && side!="Y2"){
    G4String msg = "Wrong input side given (" + side + ")! Allowed values are 'Y1' and 'Y2'";
    LOGSVC_FATAL("DcmSvc",msg.data());
    G4Exception("ICustomPlan", "GetMlcPositioning", FatalErrorInArgument, msg);
  }
  std::ifstream file(planFile);
  if (!file.is_open()) {
    G4String msg = "Could not open file: " + planFile;
    LOGSVC_FATAL("DcmSvc",msg.data());
    G4Exception("ICustomPlan", "GetMlcPositioning", FatalErrorInArgument, msg);
  }

  auto findMLCheader = [&file]() -> int {
    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        ++lineNumber;
        if (line.find("MLC") != std::string::npos) {
            return lineNumber;
        }
    }
    return -1; // Return -1 if "MLC" not found
  };

  std::string line;
  std::vector<double> mlc_y1, mlc_y2;
  auto mlc_header = findMLCheader();
  if (mlc_header<0){
    G4String msg = "Could find MLC header in file: " + planFile;
    LOGSVC_FATAL("DcmSvc",msg.data());
    G4Exception("ICustomPlan", "GetMlcPositioning", FatalErrorInArgument, msg); 
  }
  while (std::getline(file, line)) {
    std::istringstream iss(line);
    std::string value_y1, value_y2;
    // Get the values as strings separated by a comma
    if (std::getline(iss, value_y1, ',') && std::getline(iss, value_y2)) {
      // Convert string to double and add to the respective vectors
      mlc_y2.push_back(-1*std::stod(value_y1)); // For propouse proper reading from custom dat and properly oriented this (MLC lew right side orientation.) we are using -1 here. 
      mlc_y1.push_back(-1*std::stod(value_y2)); // For propouse proper reading from custom dat and properly oriented this (MLC lew right side orientation.) we are using -1 here. 
    }
  }
  file.close();
  return side=="Y1" ? std::move(mlc_y1) : std::move(mlc_y2);
}

////////////////////////////////////////////////////////////////////////////////
///
void DicomSvc::DefaultConfig(const std::string& unit) {
  if (unit.compare("WindowPreset") == 0) thisConfig()->SetTValue<std::string>(unit, std::string("d3df"));
}

////////////////////////////////////////////////////////////////////////////////
///
void DicomSvc::Configure() {
  DefineUnit<std::string>("WindowPreset");

  Configurable::DefaultConfig();
}

class IRtStructSvc::Impl {
public:
    Impl()
        : m_py_rtstruct(py::reinterpret_borrow<py::object>(
              py::module::import("dicom_rtstruct").attr("RtStructSvc")().ptr())){}

    ~Impl() {
        m_py_rtstruct.release();
    }

    void set_paths(const std::string& output_path) const {
        m_py_rtstruct.attr("set_output_path")(output_path);
        m_py_rtstruct.attr("set_project_path")(PROJECT_DATA_PATH);
    }

    void create_rtstruct(const py::object& dicom_metadata,
                         const std::string& ct_series_path,
                         const std::vector<VoxelSetDescriptor>& cells) const {
        py::list py_cells;

        for(const auto& cell : cells){
          py::dict cell_dict;
          cell_dict["label"] = cell.label;

          cell_dict["halfExtent"] = py::make_tuple(
            cell.halfExtent.x(),
            cell.halfExtent.y(),
            cell.halfExtent.z()
          );
          py::list py_centers;
          for(const auto& pt: cell.referencePoints){
            py_centers.append(py::make_tuple(pt.x(), pt.y(), pt.z()));
          }
          cell_dict["referencePoints"] = py_centers;

          py_cells.append(cell_dict);
        }
        m_py_rtstruct.attr("create_rtstruct_from_cells")(dicom_metadata, ct_series_path, py_cells);
    }

  private:
      py::object m_py_rtstruct;
  };

IRtStructSvc::IRtStructSvc()
    : m_impl(std::make_unique<Impl>())
{}

IRtStructSvc::~IRtStructSvc() = default;

void IRtStructSvc::set_paths(const std::string& output_path) const {
    m_impl->set_paths(output_path);
}

void IRtStructSvc::create_rtstruct(const py::object& dicom_metadata,
                                   const std::string& ct_series_path,
                                   const std::vector<VoxelSetDescriptor>& cells) const {
    m_impl->create_rtstruct(dicom_metadata, ct_series_path, cells);
}
////////////////////////////////////////////////////////////////////////////////
///
void DicomSvc::ExportVoxelSetToRTStruct(const std::string& ct_series_path,
                           const std::vector<VoxelSetDescriptor>& cells,
                           const std::string& output_path) const {
    m_rtstruct_svc.set_paths(output_path);
    m_rtstruct_svc.create_rtstruct(m_dicom_metadata, ct_series_path, cells);
}
////////////////////////////////////////////////////////////////////////////////
///
double DicomSvc::GetRTPlanAngle(int current_beam, int current_controlpoint) const {
  auto rtplanAngleReader = py::module::import("dicom_rtplan_angle");
  auto angleInControlpoint = rtplanAngleReader.attr("return_angle_in_controlpoint")(m_rtplan_file, current_beam,
                                                                              current_controlpoint).cast<double>();
  return angleInControlpoint;
}
////////////////////////////////////////////////////////////////////////////////
///
double DicomSvc::GetRTPlanDose(int current_beam, int current_controlpoint) const {
  auto rtplanDoseReader = py::module::import("dicom_rtplan_dose");
  auto doseInControlpoint = rtplanDoseReader.attr("return_dose_during_specified_controlpoint")(m_rtplan_file, current_beam,
                                                                                  current_controlpoint).cast<double>();
  return doseInControlpoint;
}

////////////////////////////////////////////////////////////////////////////////
///
unsigned DicomSvc::GetRTPlanNumberOfBeams(const std::string& planFile) const {
  auto rtplanMlcReader = py::module::import("dicom_rtplan_mlc");
  auto beams_counter = rtplanMlcReader.attr("return_number_of_beams")(planFile);
  return beams_counter.cast<unsigned>();
}

////////////////////////////////////////////////////////////////////////////////
///
unsigned DicomSvc::GetRTPlanNumberOfControlPoints(const std::string& planFile,unsigned beamNumber) const{
  auto rtplanMlcReader = py::module::import("dicom_rtplan_mlc");
  return rtplanMlcReader.attr("return_number_of_controlpoints")(planFile,beamNumber).cast<unsigned>();
}

////////////////////////////////////////////////////////////////////////////////
///
void DicomSvc::ExportPatientToCT(const CtTubeConfig& cfg, const std::vector<std::string>& voxel_materials, const std::string& output_path) const {
    m_ct_svc.set_paths(output_path);
    m_ct_svc.create_ct_series(m_dicom_metadata, cfg, voxel_materials);
}

////////////////////////////////////////////////////////////////////////////////
///
ControlPointConfig DicomSvc::GetControlPointConfig(int id, const std::string& planFile){
  auto dicomSvc = DicomSvc::GetInstance();
  if(!dicomSvc->Initialized()){
    dicomSvc->Initialize(svc::getFileExtenstion(planFile));
  }
  auto file = planFile;
  if(file.front() != '/'){ // the path is not absolute
    std::string data_path = PROJECT_DATA_PATH;
    file = data_path + "/" + file;
  }
  return dicomSvc->m_plan->GetControlPointConfig(id, file);
}

////////////////////////////////////////////////////////////////////////////////
///
ControlPointConfig IDicomPlan::GetControlPointConfig(int id, const std::string& planFile){
  auto config = ControlPointConfig(id, 1000, 0.);
  config.PlanFile = planFile;
  config.FieldType = "RTPlan";
  config.FieldSizeA = 23.0; // Temp
  config.FieldSizeB = 35.0; // Temp 
  return std::move(config);
}

////////////////////////////////////////////////////////////////////////////////
///
ControlPointConfig ICustomPlan::GetControlPointConfig(int id, const std::string& planFile){
  auto nEvents = GetNEvents(planFile);
  auto rotation = GetRotation(planFile);
  auto config = ControlPointConfig(id, nEvents, rotation);
  config.PlanFile = planFile;
  config.FieldType = "CustomPlan";
  config.FieldSizeA = 23.0; // Temp
  config.FieldSizeB = 35.0; // Temp 
  return std::move(config);
}
////////////////////////////////////////////////////////////////////////////////
///
int ICustomPlan::GetNEvents(const std::string& planFile) {
  std::string svalue;
  std::string line;
  std::ifstream file(planFile.c_str());
  if (file.is_open()) {
    while (getline(file, line)){
      if (line.length() > 0 && (line.rfind("# Particles:",0) == 0)) {
        std::istringstream ss(line);
        while (getline(ss, svalue,':')){
          if(svalue.rfind("#",0)!=0){
            return static_cast<int>(std::stod(svalue.c_str())); 
            }
          }
        } 
      }
    }
  return 0; 
}

////////////////////////////////////////////////////////////////////////////////
///
double ICustomPlan::GetRotation(const std::string& planFile) {
  std::string svalue;
  std::string line;
  std::ifstream file(planFile.c_str());
  if (file.is_open()) {
    while (getline(file, line)){
      if (line.length() > 0 && (line.rfind("# Rotation:",0) == 0)) {
        std::istringstream ss(line);
        while (getline(ss, svalue,':')){
          if(svalue.rfind("#",0)!=0){
            return std::stod(svalue.c_str()); 
            }
          }
        } 
      }
    }
  return 0.; 
}

////////////////////////////////////////////////////////////////////////////////
///
double DicomSvc::GetHounsfieldScaleValue(const std::string& materialName, bool normalized){
  static std::unique_ptr<toml::table> tconfig;
  if(!tconfig){
    auto hausfieldMaterialMapFile = std::string(PROJECT_DATA_PATH) + "/config/hounsfield_scale_120keV.toml";
    tconfig = std::make_unique<toml::table>(toml::parse_file(hausfieldMaterialMapFile));
    LOGSVC_INFO("DicomSvc","Build Hounsfield Material Map from: {}",hausfieldMaterialMapFile);
  }
  const toml::table& config = *tconfig;
  G4double hu_value = 0.;
  // Access values under [Hounsfield] section
  if (config["Hounsfield"].as_table()->find(materialName)!= config["Hounsfield"].as_table()->end()){
    hu_value = config["Hounsfield"][materialName].value_or(0);
    if(normalized){ // normalized (min=0.02, max=0.98 scaling)
      G4double hu_min = config["Hounsfield"]["Vacuum"].value_or(-1000);
      G4double hu_max = config["Hounsfield"]["Tungsten"].value_or(3072);
      G4double new_min = 0.02;
      G4double new_max = 0.98;
      return (hu_value-hu_min)/(hu_max-hu_min) * (new_max-new_min) + new_min;
    }
  }
  return hu_value;
}


