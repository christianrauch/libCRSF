#include "crsf/crsf.hpp"

#include <gtest/gtest.h>

using namespace crsf;

TEST(Parameters, TextSelectionOptions)
{
    parameter::TextSelection selection{{}, "Off;;High", 2, 0, 2, 0, ""};
    EXPECT_EQ(selection.option_list(), (std::vector<std::string_view>{"Off", "", "High"}));
    EXPECT_EQ(selection.selected(), "High");
    EXPECT_TRUE(selection.select("Off"));
    EXPECT_EQ(selection.value, 0);
    EXPECT_FALSE(selection.select("Low"));
    EXPECT_FALSE(selection.select("")); // not available
    EXPECT_EQ(selection.value, 0);
    selection.value = 3;
    EXPECT_EQ(selection.selected(), "");
}

TEST(Parameters, FindByFullName)
{
    ParameterTree tree;
    tree.parameters[0] = {0, false, "Device", parameter::Folder{{}, {1, 3, 5}}};
    tree.parameters[1] = {0, false, "Backpack", parameter::Folder{{}, {2}}};
    tree.parameters[2] = {1, false, "Backpack", parameter::TextSelection{}};
    tree.parameters[3] = {0, false, "TX Power (10/10mW)", parameter::Folder{{}, {4}}};
    tree.parameters[4] = {3, false, "Max Power", parameter::TextSelection{}};
    tree.parameters[5] = {0, false, "Rate (Hz)", parameter::TextSelection{}};
    EXPECT_EQ(tree.find("Backpack"), 1);
    EXPECT_EQ(tree.find("Backpack/Backpack"), 2);
    EXPECT_EQ(tree.find("TX Power"), 3);
    EXPECT_EQ(tree.find("TX Power/Max Power"), 4);
    EXPECT_EQ(tree.find("Rate (Hz)"), 5); // only the names of folders are shortened
    EXPECT_EQ(tree.find("Max Power"), std::nullopt);
    EXPECT_EQ(tree.find("Device"), std::nullopt);
}

TEST(Parameters, FindInFaultyTree)
{
    ParameterTree tree;
    tree.parameters[1] = {2, false, "a", parameter::Folder{{}, {2}}};
    tree.parameters[2] = {1, false, "b", parameter::Folder{{}, {1}}};
    tree.parameters[3] = {9, false, "c", parameter::Command{}}; // folder 9 is missing
    EXPECT_EQ(tree.find("a"), std::nullopt);
    EXPECT_EQ(tree.find("c"), std::nullopt);
}
