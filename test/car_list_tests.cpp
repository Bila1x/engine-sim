#include <gtest/gtest.h>

#include "../include/captured_keys.h"
#include "../include/car_list.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

class CarListTests : public testing::Test {
    protected:
        void SetUp() override {
            m_root = fs::absolute("car_list_test");
            fs::remove_all(m_root);
        }

        void TearDown() override { fs::remove_all(m_root); }

        std::string write(const std::string &path, const std::string &source = "public node main {}\n") {
            fs::create_directories((m_root / path).parent_path());
            std::ofstream(m_root / path) << source;
            return (m_root / path).generic_string();
        }

        void open(const std::string &currentScript = "") { m_list.open(m_root.string(), currentScript); }

        std::vector<std::string> names() const {
            std::vector<std::string> names;
            for (const CarList::Car &car : m_list.getCars()) names.push_back(car.name);
            return names;
        }

        fs::path m_root;
        CarList m_list;
};

} /* namespace */

TEST_F(CarListTests, ListsCarsBeforeBundledEngines) {
    write("assets/engines/a-pack/02.mr");
    write("assets/engines/a-pack/01.mr");
    write("cars/b-car/v8.mr");
    write("cars/b-car/v6.mr");
    const std::string first = write("cars/a-car/i4.mr");

    open();

    EXPECT_EQ(names(), (std::vector<std::string>{
        "a-car/i4", "b-car/v6", "b-car/v8", "a-pack/01", "a-pack/02" }));
    ASSERT_FALSE(m_list.getCars().empty());
    EXPECT_EQ(m_list.getCars()[0].script, first);
}

TEST_F(CarListTests, LeavesOutWhatCannotBeLoaded) {
    write("cars/README.md");
    write("cars/car/v6.mr", "import \"engine_sim.mr\"\n\n  public  node main{\n}\n");
    write("cars/car/README.md");
    write("cars/car/.tune-1a2b-0.mr"); // `./sim tune` writes these while it runs
    write("assets/engines/pack/part.mr", "public node radial {}\n");
    write("assets/engines/pack/disabled.mr", "// public node main {}\n");
    write("assets/engines/pack/other.mr", "public node main_bearing {}\n");

    open();

    EXPECT_EQ(names(), std::vector<std::string>{ "car/v6" });
}

TEST_F(CarListTests, OpensWithoutAnyCars) {
    open();
    m_list.move(1);
    m_list.startLoading();

    EXPECT_TRUE(m_list.isOpen());
    EXPECT_FALSE(m_list.isLoading());
    EXPECT_TRUE(m_list.getCars().empty());
}

TEST_F(CarListTests, SelectionStartsAtTheCurrentCarAndWraps) {
    write("cars/car/1.mr");
    write("cars/car/2.mr");
    const std::string last = write("cars/car/3.mr");

    open(last);
    EXPECT_EQ(m_list.getSelection(), 2);
    m_list.move(1);
    EXPECT_EQ(m_list.getSelection(), 0);
    m_list.move(-1);
    EXPECT_EQ(m_list.getSelection(), 2);
    m_list.move(-1);
    EXPECT_EQ(m_list.getSelection(), 1);

    m_list.close();
    EXPECT_FALSE(m_list.isOpen());

    fs::remove(last);
    open(last);
    EXPECT_EQ(m_list.getSelection(), 0);
}

TEST_F(CarListTests, ClosesOnlyOnceTheCarHasLoaded) {
    write("cars/car/1.mr");
    write("cars/car/2.mr");
    open();

    m_list.startLoading();
    m_list.move(1);
    m_list.close();
    EXPECT_TRUE(m_list.isLoading());
    EXPECT_EQ(m_list.getSelection(), 0);

    m_list.finishLoading("SCRIPT ERROR");
    EXPECT_TRUE(m_list.isOpen());
    EXPECT_FALSE(m_list.isLoading());
    EXPECT_EQ(m_list.getError(), "SCRIPT ERROR");

    m_list.move(1);
    EXPECT_EQ(m_list.getError(), "");

    m_list.startLoading();
    m_list.finishLoading("");
    EXPECT_FALSE(m_list.isOpen());
}

TEST(CapturedKeysTests, IgnoredUntilReleased) {
    CapturedKeys keys;

    EXPECT_TRUE(keys.update(1, true, true));
    EXPECT_TRUE(keys.contains(1));
    EXPECT_FALSE(keys.contains(2));

    // The list has closed, but the key is still held
    keys.update(1, false, true);
    EXPECT_TRUE(keys.contains(1));

    keys.update(1, false, false);
    EXPECT_FALSE(keys.contains(1));
}

TEST(CapturedKeysTests, HeldKeyIsOnePress) {
    CapturedKeys keys;

    EXPECT_TRUE(keys.update(1, true, true));
    EXPECT_FALSE(keys.update(1, true, true));

    keys.update(1, false, false);
    EXPECT_TRUE(keys.update(1, true, true));
}

// Such as the throttle, which should work again once the list closes
TEST(CapturedKeysTests, KeysHeldFromBeforeAreNotCaptured) {
    CapturedKeys keys;

    keys.update(1, false, true);
    EXPECT_FALSE(keys.update(1, true, true));
    EXPECT_FALSE(keys.contains(1));

    keys.update(1, true, false);
    EXPECT_TRUE(keys.update(1, true, true));
}
