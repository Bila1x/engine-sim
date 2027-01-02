#include <gtest/gtest.h>

#include "../include/options_menu.h"

#include <limits>

TEST(OptionsMenuTests, DefaultsAndOpenClose) {
    OptionsMenu menu;

    EXPECT_FALSE(menu.isOpen());
    EXPECT_EQ(menu.getSelection(), 0);
    EXPECT_TRUE(menu.isGearWhineEnabled());
    EXPECT_FLOAT_EQ(menu.getGearWhineVolume(), 1.0f);

    // Input while closed is ignored
    menu.move(1);
    menu.activate();
    menu.adjust(1);
    EXPECT_EQ(menu.getSelection(), 0);
    EXPECT_TRUE(menu.isGearWhineEnabled());
    EXPECT_FLOAT_EQ(menu.getGearWhineVolume(), 1.0f);

    menu.open();
    EXPECT_TRUE(menu.isOpen());

    menu.close();
    EXPECT_FALSE(menu.isOpen());
}

TEST(OptionsMenuTests, SelectionWrapsAround) {
    OptionsMenu menu;
    menu.open();

    EXPECT_EQ(menu.getSelection(), static_cast<int>(OptionsMenu::Item::GearWhineEnabled));

    menu.move(1);
    EXPECT_EQ(menu.getSelection(), static_cast<int>(OptionsMenu::Item::GearWhineVolume));

    menu.move(1);
    EXPECT_EQ(menu.getSelection(), static_cast<int>(OptionsMenu::Item::GearWhineEnabled));

    menu.move(-1);
    EXPECT_EQ(menu.getSelection(), static_cast<int>(OptionsMenu::Item::GearWhineVolume));

    menu.move(-3);
    EXPECT_EQ(menu.getSelection(), static_cast<int>(OptionsMenu::Item::GearWhineEnabled));

    menu.move(0);
    EXPECT_EQ(menu.getSelection(), static_cast<int>(OptionsMenu::Item::GearWhineEnabled));
}

TEST(OptionsMenuTests, TogglesGearWhineWithActivateAndAdjust) {
    OptionsMenu menu;
    menu.open();

    EXPECT_TRUE(menu.isGearWhineEnabled());

    menu.activate();
    EXPECT_FALSE(menu.isGearWhineEnabled());

    menu.activate();
    EXPECT_TRUE(menu.isGearWhineEnabled());

    menu.adjust(1);
    EXPECT_FALSE(menu.isGearWhineEnabled());

    menu.adjust(-1);
    EXPECT_TRUE(menu.isGearWhineEnabled());

    menu.adjust(0);
    EXPECT_TRUE(menu.isGearWhineEnabled());

    // Activate on the volume row does not toggle gear whine
    menu.move(1);
    menu.activate();
    EXPECT_TRUE(menu.isGearWhineEnabled());
}

TEST(OptionsMenuTests, StepsGearWhineVolumeNormalAndFine) {
    OptionsMenu menu;
    menu.open();
    menu.move(1);

    menu.adjust(1);
    EXPECT_NEAR(menu.getGearWhineVolume(), 1.10f, 1e-5f);

    menu.adjust(-2);
    EXPECT_NEAR(menu.getGearWhineVolume(), 0.90f, 1e-5f);

    menu.adjust(1, true);
    EXPECT_NEAR(menu.getGearWhineVolume(), 0.95f, 1e-5f);

    menu.adjust(-3, true);
    EXPECT_NEAR(menu.getGearWhineVolume(), 0.80f, 1e-5f);

    menu.adjust(0, true);
    EXPECT_NEAR(menu.getGearWhineVolume(), 0.80f, 1e-5f);
}

TEST(OptionsMenuTests, ClampsGearWhineVolumeToRange) {
    OptionsMenu menu;

    menu.setGearWhineVolume(-0.5f);
    EXPECT_FLOAT_EQ(menu.getGearWhineVolume(), 0.0f);

    menu.setGearWhineVolume(3.5f);
    EXPECT_FLOAT_EQ(menu.getGearWhineVolume(), 2.0f);

    menu.setGearWhineVolume(std::numeric_limits<float>::quiet_NaN());
    EXPECT_FLOAT_EQ(menu.getGearWhineVolume(), 0.0f);

    menu.open();
    menu.move(1);

    menu.adjust(-1);
    EXPECT_FLOAT_EQ(menu.getGearWhineVolume(), 0.0f);

    menu.adjust(25);
    EXPECT_FLOAT_EQ(menu.getGearWhineVolume(), 2.0f);

    menu.adjust(1, true);
    EXPECT_FLOAT_EQ(menu.getGearWhineVolume(), 2.0f);
}
