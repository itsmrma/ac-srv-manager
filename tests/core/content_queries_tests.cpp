// Picker queries over the Mod Library: car search and brand/class/tag filters, track search,
// Track Layout resolution, checksum sources and the LEGAL_TYRES options of a car selection.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/library/content_queries.hpp>

#include <string>
#include <vector>

using namespace ac_srv::core::library;

namespace
{
    Car make_car(std::string id, std::string name, std::string brand, std::string car_class, std::vector<std::string> tags = {})
    {
        Car car;
        car.id = std::move(id);
        car.name = std::move(name);
        car.brand = std::move(brand);
        car.car_class = std::move(car_class);
        car.tags = std::move(tags);
        return car;
    }

    std::vector<Car> sample_cars()
    {
        return {
            make_car("abarth500", "Abarth 500 EsseEsse", "Abarth", "street", {"#Small Sports", "fwd", "manual"}),
            make_car("bmw_m3_e30", "BMW M3 E30", "BMW", "race", {"rwd", "manual"}),
            make_car("bmw_z4_gt3", "BMW Z4 GT3", "BMW", "race", {"rwd", "#GT3"}),
            make_car("ks_ferrari_488_gt3", "Ferrari 488 GT3", "Ferrari", "Race", {"RWD", "#gt3"}),
        };
    }

    template <typename Item>
    std::vector<std::string> ids(const std::vector<Item>& items)
    {
        std::vector<std::string> result;
        for (const auto& item : items) result.push_back(item.id);
        return result;
    }

    TrackLayout layout(std::string id, std::string name, int pitboxes = 0)
    {
        TrackLayout l;
        l.id = std::move(id);
        l.name = std::move(name);
        l.pitboxes = pitboxes;
        return l;
    }
}

TEST_CASE("Car search matches every word against id, name and brand, ignoring case", "[library][queries]")
{
    const auto cars = sample_cars();

    CHECK(ids(filter_cars(cars, {})) == std::vector<std::string>{"abarth500", "bmw_m3_e30", "bmw_z4_gt3", "ks_ferrari_488_gt3"});
    CHECK(ids(filter_cars(cars, {.search = "bmw"})) == std::vector<std::string>{"bmw_m3_e30", "bmw_z4_gt3"});
    CHECK(ids(filter_cars(cars, {.search = "  gt3  ferrari "})) == std::vector<std::string>{"ks_ferrari_488_gt3"});
    CHECK(ids(filter_cars(cars, {.search = "ESSE"})) == std::vector<std::string>{"abarth500"});
    CHECK(filter_cars(cars, {.search = "porsche"}).empty());
}

TEST_CASE("Car filters narrow by brand, class and tag, combined with search", "[library][queries]")
{
    const auto cars = sample_cars();

    CHECK(ids(filter_cars(cars, {.brand = "BMW"})) == std::vector<std::string>{"bmw_m3_e30", "bmw_z4_gt3"});
    CHECK(ids(filter_cars(cars, {.car_class = "race"})) == std::vector<std::string>{"bmw_m3_e30", "bmw_z4_gt3", "ks_ferrari_488_gt3"});
    CHECK(ids(filter_cars(cars, {.tag = "#gt3"})) == std::vector<std::string>{"bmw_z4_gt3", "ks_ferrari_488_gt3"});
    CHECK(ids(filter_cars(cars, {.search = "z4", .car_class = "RACE", .tag = "rwd"})) == std::vector<std::string>{"bmw_z4_gt3"});
    CHECK(filter_cars(cars, {.brand = "Abarth", .tag = "rwd"}).empty());
}

TEST_CASE("Car facets list each brand, class and tag once, sorted without regard to case", "[library][queries]")
{
    const auto facets = car_facets(sample_cars());

    CHECK(facets.brands == std::vector<std::string>{"Abarth", "BMW", "Ferrari"});
    CHECK(facets.classes == std::vector<std::string>{"race", "street"});
    CHECK(facets.tags == std::vector<std::string>{"#GT3", "#Small Sports", "fwd", "manual", "rwd"});
}

TEST_CASE("Track search matches the track and any of its layouts", "[library][queries]")
{
    std::vector<Track> tracks(2);
    tracks[0].id = "ks_nordschleife";
    tracks[0].name = "Nordschleife";
    tracks[0].layouts = {layout("endurance", "Nordschleife - Endurance"), layout("touristenfahrten", "Nordschleife - Tourist")};
    tracks[1].id = "magione";
    tracks[1].name = "Magione";
    tracks[1].layouts = {layout("", "Magione")};
    tracks[1].layouts[0].country = "Italy";

    CHECK(ids(filter_tracks(tracks, "")) == std::vector<std::string>{"ks_nordschleife", "magione"});
    CHECK(ids(filter_tracks(tracks, "tourist")) == std::vector<std::string>{"ks_nordschleife"});
    CHECK(ids(filter_tracks(tracks, "MAG")) == std::vector<std::string>{"magione"});
    CHECK(ids(filter_tracks(tracks, "italy")) == std::vector<std::string>{"magione"});
}

TEST_CASE("CONFIG_TRACK resolves to a Track Layout of single- and multi-layout tracks", "[library][queries]")
{
    Track single;
    single.id = "magione";
    single.layouts = {layout("", "Magione", 18)};

    Track multi;
    multi.id = "ks_nordschleife";
    multi.layouts = {layout("endurance", "Endurance", 120), layout("nordschleife", "Nordschleife", 24)};

    Track both; // default layout plus named ones (e.g. a track with an extra reverse layout)
    both.id = "ks_vallelunga";
    both.layouts = {layout("", "Vallelunga", 30), layout("club_circuit", "Club", 20)};

    REQUIRE(find_layout(single, "") != nullptr);
    CHECK(find_layout(single, "")->pitboxes == 18);
    CHECK(find_layout(single, "gp") == nullptr);

    CHECK(find_layout(multi, "") == nullptr); // a multi-layout track needs CONFIG_TRACK
    REQUIRE(find_layout(multi, "nordschleife") != nullptr);
    CHECK(find_layout(multi, "nordschleife")->pitboxes == 24);
    REQUIRE(find_layout(multi, "Endurance") != nullptr);
    CHECK(find_layout(multi, "Endurance")->id == "endurance");

    CHECK(find_layout(both, "")->name == "Vallelunga");
    CHECK(find_layout(both, "club_circuit")->name == "Club");
}

TEST_CASE("A car's checksum source is data.acd when packed, else the unpacked data folder", "[library][queries]")
{
    Car car;
    CHECK(checksum_source(car) == ChecksumSource::Missing);
    car.has_data_folder = true;
    CHECK(checksum_source(car) == ChecksumSource::DataFolder);
    car.has_data_acd = true;
    CHECK(checksum_source(car) == ChecksumSource::DataAcd);
}

TEST_CASE("LEGAL_TYRES options are the compounds of the selected cars, each short name once", "[library][queries]")
{
    auto abarth = make_car("abarth500", "Abarth", "Abarth", "street");
    abarth.tyre_compounds = {{"ST", "Street"}, {"SM", "Semislicks"}};
    auto bmw = make_car("bmw_m3_e30", "BMW", "BMW", "race");
    bmw.tyre_compounds = {{"SM", "Semislicks"}, {"SV", "Street 90s"}, {"H", "Hard"}};
    const auto no_data = make_car("mod", "Mod", "", "");

    const std::vector<Car> selected{abarth, bmw, no_data};
    const auto options = legal_tyre_options(selected);

    std::vector<std::string> short_names;
    for (const auto& o : options) short_names.push_back(o.short_name);
    CHECK(short_names == std::vector<std::string>{"H", "SM", "ST", "SV"});
    CHECK(options[1].name == "Semislicks");
    CHECK(legal_tyre_options(std::vector<Car>{}).empty());
}
