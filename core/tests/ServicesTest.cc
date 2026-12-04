#include "gtest/gtest.h"

#include "Services.hh"

TEST(ServicesTest, GetsFileExtension) {
  EXPECT_EQ(svc::getFileExtenstion("/tmp/report.csv"), "csv");
  EXPECT_EQ(svc::getFileExtenstion("README"), "");
}

TEST(ServicesTest, GetsFileName) {
  EXPECT_EQ(svc::getFileName("/tmp/report.csv"), "report");
  EXPECT_EQ(svc::getFileName("C:\\tmp\\report.csv"), "report");
}

TEST(ServicesTest, ConvertsTextToLowercase) {
  EXPECT_EQ(svc::tolower("G4RT Test"), "g4rt test");
  EXPECT_EQ(svc::tolower("Already lower"), "already lower");
}