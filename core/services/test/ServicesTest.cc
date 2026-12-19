#include "gtest/gtest.h"

#include "Services.hh"
#include "G4Box.hh"
#include "G4LogicalVolume.hh"
#include "G4PVPlacement.hh"
#include "G4ThreeVector.hh"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

class TempDirFixture : public ::testing::Test {
protected:
  fs::path tempDir;

  void SetUp() override {
    auto info = ::testing::UnitTest::GetInstance()->current_test_info();
    tempDir = fs::temp_directory_path() /
              (std::string("g4rt_services_test_") + info->name());
    fs::remove_all(tempDir);
    fs::create_directories(tempDir);
  }

  void TearDown() override {
    fs::remove_all(tempDir);
  }
};

}  // namespace

// -----------------------------------------------------------------------------
// Date / Time
// -----------------------------------------------------------------------------

TEST(ServicesTest, CurrentDateAndDateTimeFormats) {
  std::string date = svc::currentDate();
  std::string dateTime = svc::currentDateTime();

  // YYYY-MM-DD
  EXPECT_TRUE(std::regex_match(date, std::regex(R"(\d{4}-\d{2}-\d{2})")));
  // YYYY-MM-DD.HH:MM:SS
  EXPECT_TRUE(std::regex_match(dateTime, std::regex(R"(\d{4}-\d{2}-\d{2}\.\d{2}:\d{2}:\d{2})")));
  EXPECT_EQ(dateTime.substr(0, dateTime.find('.')), date);
}

// -----------------------------------------------------------------------------
// String / File path utilities
// -----------------------------------------------------------------------------

TEST(ServicesTest, GetsFileExtension) {
  EXPECT_EQ(svc::getFileExtenstion("/tmp/report.csv"), "csv");
  EXPECT_EQ(svc::getFileExtenstion("/tmp/archive.tar.gz"), "gz");
  EXPECT_EQ(svc::getFileExtenstion("README"), "");
  EXPECT_EQ(svc::getFileExtenstion(".gitignore"), "");
}

TEST(ServicesTest, GetsFileName) {
  EXPECT_EQ(svc::getFileName("/tmp/report.csv"), "report");
  EXPECT_EQ(svc::getFileName("C:\\tmp\\report.csv"), "report");
  EXPECT_EQ(svc::getFileName("README"), "README");
  EXPECT_EQ(svc::getFileName("/tmp/archive.tar.gz"), "archive.tar");
}

TEST(ServicesTest, ConvertsTextToLowercase) {
  EXPECT_EQ(svc::tolower("G4RT Test"), "g4rt test");
  EXPECT_EQ(svc::tolower("Already lower"), "already lower");
  EXPECT_EQ(svc::tolower(""), "");
}

TEST(ServicesTest, ToStringFormatting) {
  EXPECT_EQ(svc::to_string(3.14159), "3.14");
  EXPECT_EQ(svc::to_string(true), "TRUE");
  EXPECT_EQ(svc::to_string(false), "FALSE");

  G4bool g4t = true;
  G4bool g4f = false;
  EXPECT_EQ(svc::to_string(g4t), "TRUE");
  EXPECT_EQ(svc::to_string(g4f), "FALSE");

  G4String g4s("dose3d");
  EXPECT_EQ(svc::to_string(g4s), "dose3d");
}

TEST(ServicesTest, CheckItemInMap) {
  std::map<std::string, int> items = {{"a", 1}, {"b", 2}};
  EXPECT_TRUE(svc::checkItem(items, std::string("a")));
  EXPECT_FALSE(svc::checkItem(items, std::string("c")));
}

TEST(ServicesTest, SciStrToDouble) {
  EXPECT_DOUBLE_EQ(svc::scistr_to_double("1.5e-3"), 0.0015);
  EXPECT_DOUBLE_EQ(svc::scistr_to_double("2.5E+2"), 250.0);
  EXPECT_DOUBLE_EQ(svc::scistr_to_double("42.5"), 42.5);
  EXPECT_THROW(svc::scistr_to_double("not_a_number"), std::string);
}

TEST(ServicesTest, InvalidArgumentErrorThrows) {
  EXPECT_THROW(svc::invalidArgumentError("ServicesTest", "bad value"),
               std::invalid_argument);
}

TEST(ServicesTest, GetHashedStrFromIndexes) {
  auto h1 = svc::getHashedStrFromIndexes({1, 2, 3});
  auto h2 = svc::getHashedStrFromIndexes({1, 2, 3});
  auto h3 = svc::getHashedStrFromIndexes({1, 23});

  EXPECT_EQ(h1, h2);
  EXPECT_NE(h1, h3);
  EXPECT_EQ(svc::getHashedStrFromIndexes({}), std::hash<std::string>{}(""));
}

// -----------------------------------------------------------------------------
// Math / Geant4 utilities
// -----------------------------------------------------------------------------

TEST(ServicesTest, RoundWithPrec) {
  EXPECT_DOUBLE_EQ(svc::round_with_prec(3.14159, 2), 3.14);
  EXPECT_DOUBLE_EQ(svc::round_with_prec(3.146, 2), 3.15);

  G4ThreeVector v(1.234, 5.678, -9.012);
  G4ThreeVector r = svc::round_with_prec(v, 2);
  EXPECT_DOUBLE_EQ(r.getX(), 1.23);
  EXPECT_DOUBLE_EQ(r.getY(), 5.68);
  EXPECT_DOUBLE_EQ(r.getZ(), -9.01);
}

TEST(ServicesTest, LinearizeG4ThreeVector) {
  G4ThreeVector v1(1.0, 2.0, 3.0);
  G4ThreeVector v2(4.0, 5.0, 6.0);

  EXPECT_EQ(svc::linearizeG4ThreeVector(v1), (std::vector<double>{1.0, 2.0, 3.0}));
  EXPECT_EQ(svc::linearizeG4ThreeVector({v1, v2}),
            (std::vector<double>{1.0, 2.0, 3.0, 4.0, 5.0, 6.0}));
}

TEST(ServicesTest, GetHalfSizeFromG4Box) {
  G4Box box("TestBox", 10.0, 20.0, 30.0);
  G4LogicalVolume logical(&box, nullptr, "TestLogical");
  G4PVPlacement physical(nullptr, G4ThreeVector(), &logical, "TestPhysical",
                         nullptr, false, 0);

  G4ThreeVector half = svc::getHalfSize(&physical);
  EXPECT_DOUBLE_EQ(half.getX(), 10.0);
  EXPECT_DOUBLE_EQ(half.getY(), 20.0);
  EXPECT_DOUBLE_EQ(half.getZ(), 30.0);
}

// -----------------------------------------------------------------------------
// Filesystem / CSV utilities
// -----------------------------------------------------------------------------

TEST_F(TempDirFixture, CreateDirIfNotExists) {
  fs::path target = tempDir / "nested" / "dir";
  EXPECT_FALSE(fs::exists(target));

  std::string created = svc::createDirIfNotExits(target.string());
  EXPECT_EQ(created, target.string());
  EXPECT_TRUE(fs::is_directory(target));

  EXPECT_EQ(svc::createDirIfNotExits(target.string()), target.string());
}

TEST_F(TempDirFixture, CreateCurrentDateDirIfNotExists) {
  std::string expected = (tempDir / svc::currentDate()).string();
  std::string created = svc::createCurrentDateDirIfNotExits(tempDir.string());
  EXPECT_EQ(created, expected);
  EXPECT_TRUE(fs::is_directory(created));

  std::string createdWithSlash =
      svc::createCurrentDateDirIfNotExits(tempDir.string() + "/");
  EXPECT_EQ(createdWithSlash, expected);
}

TEST_F(TempDirFixture, CreateOutputDirWithUserPath) {
  std::string expected = (tempDir / svc::currentDate()).string();
  std::string created = svc::createOutputDir(tempDir.string());
  EXPECT_EQ(created, expected);
  EXPECT_TRUE(fs::is_directory(created));
}

TEST_F(TempDirFixture, CheckAndDeleteFile) {
  fs::path file = tempDir / "sample.txt";
  EXPECT_FALSE(svc::checkIfFileExist(""));
  EXPECT_FALSE(svc::checkIfFileExist(file.string()));

  {
    std::ofstream ofs(file);
    ofs << "hello";
  }
  EXPECT_TRUE(svc::checkIfFileExist(file.string()));

  svc::deleteFileIfExists(file.string());
  EXPECT_FALSE(fs::exists(file));

  EXPECT_NO_THROW(svc::deleteFileIfExists(file.string()));
}

TEST_F(TempDirFixture, GetFilesInDir) {
  std::ofstream(tempDir / "a.txt") << "1";
  std::ofstream(tempDir / "b.csv") << "2";
  std::ofstream(tempDir / "c.txt") << "3";

  EXPECT_TRUE(svc::getFilesInDir("").empty());

  auto allFiles = svc::getFilesInDir(tempDir.string());
  EXPECT_EQ(allFiles.size(), 3u);

  auto txtFiles = svc::getFilesInDir(tempDir.string(), ".txt");
  EXPECT_EQ(txtFiles.size(), 2u);
  for (const auto& f : txtFiles) {
    EXPECT_NE(f.find(".txt"), std::string::npos);
  }
}

TEST_F(TempDirFixture, CountDirsInLocation) {
  fs::create_directories(tempDir / "run");
  fs::create_directories(tempDir / "run_1");
  fs::create_directories(tempDir / "run_2");
  fs::create_directories(tempDir / "other");

  EXPECT_EQ(svc::countDirsInLocation(tempDir.string(), "run"), 3u);
  EXPECT_EQ(svc::countDirsInLocation(tempDir.string(), "missing"), 0u);
}

TEST_F(TempDirFixture, ReadCsv) {
  fs::path csvPath = tempDir / "data.csv";
  {
    std::ofstream ofs(csvPath);
    ofs << "# comment line\n";
    ofs << "1.0,2.0e1,3.5\n";
    ofs << "4.0,5.0,6.0 # trailing comment\n";
  }

  std::map<std::string, std::vector<double>*> data;
  ASSERT_TRUE(svc::readCsv(csvPath.string(), data));
  ASSERT_EQ(data.size(), 3u);
  ASSERT_EQ(data["Col0"]->size(), 2u);
  EXPECT_DOUBLE_EQ(data["Col0"]->at(0), 1.0);
  EXPECT_DOUBLE_EQ(data["Col1"]->at(0), 20.0);
  EXPECT_DOUBLE_EQ(data["Col2"]->at(0), 3.5);
  EXPECT_DOUBLE_EQ(data["Col0"]->at(1), 4.0);

  for (auto& kv : data) {
    delete kv.second;
  }

  std::map<std::string, std::vector<double>*> missing;
  EXPECT_FALSE(svc::readCsv((tempDir / "nope.csv").string(), missing));
}
