/*
 *   AviTab - Aviator's Virtual Tablet
 *   Copyright (C) 2018-2026 Folke Will and Avitab Contributors
 *
 *   This program is free software: you can redistribute it and/or modify
 *   it under the terms of the GNU Affero General Public License as published by
 *   the Free Software Foundation, either version 3 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU Affero General Public License for more details.
 *
 *   You should have received a copy of the GNU Affero General Public License
 *   along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "Calibration.h"
#include "Logger.h"
#include <fmt/core.h>
#include <stdexcept>
#include <cmath>

namespace maps {

Calibration::Calibration()
:   logger::Logger("calib")
{
}

void Calibration::setHash(const std::string &s) {
    regHash = s;
}

void Calibration::setPoint1(double x, double y, world::Location loc) {
    LOGD(fmt::format("{:4.10F},{:4.10F} -> {:4.10F},{:4.10F}", x, y, loc.latDegrees(), loc.lonDegrees()));
    regX1 = x;
    regY1 = y;
    regLoc1 = loc;
}

void Calibration::setPoint2(double x, double y, world::Location loc) {
    if ((loc == regLoc1) || (x == regX1 && y == regY1)) {
        throw std::runtime_error("Must be two different points");
    }
    LOGD(fmt::format("{:4.10F},{:4.10F} -> {:4.10F},{:4.10F}", x, y, loc.latDegrees(), loc.lonDegrees()));
    regX2 = x;
    regY2 = y;
    regLoc2 = loc;
}

void Calibration::setPoint3(double x, double y, world::Location loc) {
    if (((loc == regLoc1) || (x == regX1 && y == regY1)) ||
        ((loc == regLoc2) || (x == regX2 && y == regY2))) {
        throw std::runtime_error("Must be two different points");
    }
    LOGD(fmt::format("{:4.10F},{:4.10F} -> {:4.10F},{:4.10F}", x, y, loc.latDegrees(), loc.lonDegrees()));
    regX3 = x;
    regY3 = y;
    regLoc3 = loc;
    northOffsetAngle = std::numeric_limits<double>::quiet_NaN();
    
    calculateLocalCalibration();
}

void Calibration::setAngle(double angle) {
    LOGD(fmt::format("{:4.10F}", angle));
    northOffsetAngle = angle;
    regX3 = std::numeric_limits<double>::quiet_NaN();
    regY3 = std::numeric_limits<double>::quiet_NaN();
    regLoc3 = world::Location();

    calculateLocalCalibration();
}

void Calibration::setPreRotate(int angle) {
    preRotate = angle;
}

std::string Calibration::toString() const {
    nlohmann::json json;

    if (offsetAngleDefined) {
        json["calibration"] =
                    {
                        {"hash", regHash},
                        {"prerotate", preRotate},

                        {"x1", regX1},
                        {"y1", regY1},
                        {"longitude1", regLoc1.lonDegrees()},
                        {"latitude1", regLoc1.latDegrees()},

                        {"x2", regX2},
                        {"y2", regY2},
                        {"longitude2", regLoc2.lonDegrees()},
                        {"latitude2", regLoc2.latDegrees()},

                        {"northOffsetAngle", northOffsetAngle},
                    };
    } else {
        json["calibration"] =
                    {
                        {"hash", regHash},
                        {"prerotate", preRotate},

                        {"x1", regX1},
                        {"y1", regY1},
                        {"longitude1", regLoc1.lonDegrees()},
                        {"latitude1", regLoc1.latDegrees()},

                        {"x2", regX2},
                        {"y2", regY2},
                        {"longitude2", regLoc2.lonDegrees()},
                        {"latitude2", regLoc2.latDegrees()},

                        {"x3", regX3},
                        {"y3", regY3},
                        {"longitude3", regLoc3.lonDegrees()},
                        {"latitude3", regLoc3.latDegrees()},
                    };
    }
    return json.dump(2);
}

void Calibration::fromLocalJson(const nlohmann::json &json) {
    LOGI(fmt::format("Using local hash-mapped json calibration file"));
    using j = nlohmann::json;

    preRotate = json.value("/calibration/prerotate"_json_pointer, 0);

    regLoc1 = world::Location::fromGCS(json[j::json_pointer("/calibration/latitude1")],
        json[j::json_pointer("/calibration/longitude1")]);
    regX1 = json[j::json_pointer("/calibration/x1")];
    regY1 = json[j::json_pointer("/calibration/y1")];

    regLoc2 = world::Location::fromGCS(json[j::json_pointer("/calibration/latitude2")],
        json[j::json_pointer("/calibration/longitude2")]);
    regX2 = json[j::json_pointer("/calibration/x2")];
    regY2 = json[j::json_pointer("/calibration/y2")];

    regLoc3 = world::Location();
    auto lat = json.value("/calibration/latitude3"_json_pointer, std::numeric_limits<double>::quiet_NaN());
    auto lon = json.value("/calibration/longitude3"_json_pointer, std::numeric_limits<double>::quiet_NaN());
    if (!std::isnan(lat) && !std::isnan(lon)) regLoc3 = world::Location::fromGCS(lat, lon);
    regX3 = json.value("/calibration/x3"_json_pointer, std::numeric_limits<double>::quiet_NaN());
    regY3 = json.value("/calibration/y3"_json_pointer, std::numeric_limits<double>::quiet_NaN());

    northOffsetAngle = json.value("/calibration/northOffsetAngle"_json_pointer, std::numeric_limits<double>::quiet_NaN());

    calculateLocalCalibration();
}

void Calibration::fromChartfoxJson(const nlohmann::json &json, double aspectRatio) {
    LOGI(fmt::format("Using calibration metadata from Chartfox:"));
    double k = json.value("/k"_json_pointer, std::numeric_limits<double>::quiet_NaN());
    int page = json.value("/page"_json_pointer, 0);
    int pdf_page_rotation = json.value("/pdf_page_rotation"_json_pointer, 0);
    double transform_angle = json.value("/transform_angle"_json_pointer, std::numeric_limits<double>::quiet_NaN());
    double tx = json.value("/tx"_json_pointer, std::numeric_limits<double>::quiet_NaN());
    double ty = json.value("/ty"_json_pointer, std::numeric_limits<double>::quiet_NaN());
    LOGD(fmt::format("page={}, pdf_page_rotation={}", page, pdf_page_rotation));

    calculateChartfoxCalibration(k, transform_angle, tx, ty, aspectRatio);
}

void Calibration::fromJsonString(const std::string& s, double aspectRatio) {
    nlohmann::json json = nlohmann::json::parse(s);
    isChartfoxGeoreferenced = json.is_array() && (json.size() == 1);

    if (isChartfoxGeoreferenced) {
        fromChartfoxJson(json.at(0), aspectRatio);
    } else {
        fromLocalJson(json);
    }
}

std::string Calibration::getKmlTagData(const std::string kml, const std::string tag) const {
    std::size_t start = kml.find("<" + tag + ">") + tag.length() + 2;
    std::size_t end = kml.find("</" + tag + ">");
    if ((start == std::string::npos) || (end == std::string::npos)) {
        return "0.0"; // Should then fail to calibrate. Send suspect KML to devs
    } else {
        std::string data = kml.substr(start, end - start);
        return data;
    }
}

std::pair<double, double> Calibration::rotate(double x, double y, double angleDegrees) const {
    double a = angleDegrees * world::DEG_TO_RAD;
    double xr = x * std::cos(a) - y * sin(a);
    double yr = x * std::sin(a) + y * cos(a);
    return std::make_pair(xr, yr);
}

void Calibration::fromKmlString(const std::string& s) {
    double north = stof(getKmlTagData(s, "north"));
    double south = stof(getKmlTagData(s, "south"));
    double east = stof(getKmlTagData(s, "east"));
    double west = stof(getKmlTagData(s, "west"));
    double rotation = (getKmlTagData(s, "rotation") == "") ? 0 : stof(getKmlTagData(s, "rotation"));
    LOGD(fmt::format("N {:4.6F}, S {:4.6F}, E {:4.6F}, W {:4.6F},  R {:4.6F}", north, south, east, west, rotation));

    // Convert from GCS(lat/lon) to Mercator equirectangular - returns pair(lat, lon)
    auto nw = world::Location::fromGCS(north, west).toMercator();
    auto ne = world::Location::fromGCS(north, east).toMercator();
    auto se = world::Location::fromGCS(south, east).toMercator();

    // Rotate about the centre
    auto cx = (nw.second + se.second) / 2; // Calculate centre (cx,cy)
    auto cy = (nw.first + se.first) / 2;
    auto nw0 = std::make_pair(nw.second - cx, nw.first - cy); // Translate so centre is (0,0)
    auto ne0 = std::make_pair(ne.second - cx, ne.first - cy); // For these new pairs, x/lon is first, y/lat is second
    auto se0 = std::make_pair(se.second - cx, se.first - cy);
    auto nwr = rotate(nw0.first, nw0.second, rotation); // Rotate about centre (0,0)
    auto ner = rotate(ne0.first, ne0.second, rotation); // pair(x/lon, y/lat) -> pair(x/lon, y/lat)
    auto ser = rotate(se0.first, se0.second, rotation);
    // Convert back to GCS(lat/lon) from centre as (0,0)
    auto nwRef = world::Location::fromMercator(nwr.second + cy, nwr.first + cx); // fromMercator takes (y/lat, x/lon)
    auto neRef = world::Location::fromMercator(ner.second + cy, ner.first + cx);
    auto seRef = world::Location::fromMercator(ser.second + cy, ser.first + cx);

    LOGD(fmt::format("NW  {:4.6F}, {:4.6F}", nwRef.lonDegrees(), nwRef.latDegrees())); // nwRef x/lon 1st, y/lat 2nd
    LOGD(fmt::format("NE  {:4.6F}, {:4.6F}", neRef.lonDegrees(), neRef.latDegrees()));
    LOGD(fmt::format("SE  {:4.6F}, {:4.6F}", seRef.lonDegrees(), seRef.latDegrees()));

    setPoint1(0, 0, nwRef);
    setPoint2(1, 0, neRef);
    setPoint3(1, 1, seRef);
}

bool Calibration::hasCalibration() const {
    return isCalibrated;
}

std::string Calibration::getReport() const {
    return report;
}

void Calibration::calculateLocalCalibration() {
    report = "Not calibrated";

    auto xy1 = regLoc1.toMercator();
    auto xy2 = regLoc2.toMercator();

    LOGD(fmt::format("ref1 {:4.6F}, {:4.6F} => {:4.6F}, {:4.6F}", regX1, regY1, regLoc1.latDegrees(), regLoc1.lonDegrees()));
    LOGD(fmt::format("ref1 after mercator        {:4.6F}, {:4.6F}", xy1.first, xy1.second));
    LOGD(fmt::format("ref2 {:4.6F}, {:4.6F} => {:4.6F}, {:4.6F}", regX2, regY1, regLoc2.latDegrees(), regLoc2.lonDegrees()));
    LOGD(fmt::format("ref2 after mercator        {:4.6F}, {:4.6F}", xy2.first, xy2.second));

    // Handle legacy calibration .json files with angle implicitly = 0
    if (std::isnan(northOffsetAngle) && std::isnan(regX3)) {
        northOffsetAngle = 0.0;
    }

    if (!std::isnan(northOffsetAngle) && std::isnan(regX3)) {
        offsetAngleDefined = true;
        LOGD(fmt::format("North offset angle defined as {:4.4F}", northOffsetAngle));
        LOGD(fmt::format("PixelsToWorld ..."));
        lePixelsToWorld.initialiseFrom2PointsAndAngleP2W(xy1.second, xy1.first, regX1, regY1,
                                                         xy2.second, xy2.first, regX2, regY2,
                                                         northOffsetAngle);
        LOGD(fmt::format("WorldToPixels ..."));
        leWorldToPixels.initialiseFrom2PointsAndAngleW2P(regX1, regY1, xy1.second, xy1.first,
                                                         regX2, regY2, xy2.second, xy2.first,
                                                         northOffsetAngle);
        define2PAThirdVertex();

    } else if (!std::isnan(regX3) && std::isnan(northOffsetAngle)) {
        offsetAngleDefined = false;
        LOGD(fmt::format("point3 defined"));
        auto xy3 = regLoc3.toMercator();
        LOGD(fmt::format("ref3 {:4.6F}, {:4.6F} => {:4.6F}, {:4.6F}", regX3, regY3, regLoc3.latDegrees(), regLoc3.lonDegrees()));
        LOGD(fmt::format("ref3 after mercator        {:4.6F}, {:4.6F}", xy3.first, xy3.second));

        LOGD(fmt::format("WorldToPixels ..."));
        leWorldToPixels.initialiseFrom3PointsW2P(regX1, regY1, xy1.second, xy1.first,
                                                 regX2, regY2, xy2.second, xy2.first,
                                                 regX3, regY3, xy3.second, xy3.first);
        LOGD(fmt::format("PixelsToWorld ..."));
        lePixelsToWorld.initialiseFrom3PointsP2W(xy1.second, xy1.first, regX1, regY1,
                                                 xy2.second, xy2.first, regX2, regY2,
                                                 xy3.second, xy3.first, regX3, regY3);

        northOffsetAngle = leWorldToPixels.getAngleDegrees();
        LOGD(fmt::format("Calculated northOffsetAngle = {:4.10F}", northOffsetAngle));

    } else {
        LOGE(fmt::format("ERROR - Both northOffsetAngle and point3 are defined"));
        return;
    }

    if (isEnabled(logger::Logger::D)) {
        logDebugInfo();
    }

    if (checkNoNanCoefficients() && checkRefRecalculation() && 
        checkCornerRoundTrip() && checkTriangle()) {
        isCalibrated = true;
        if (std::abs(std::round(northOffsetAngle)) > 0.5) {
            report += ".\nNorth offset angle = " + std::to_string(int(std::round(northOffsetAngle)));
        }
    }

    LOGI(fmt::format("Calibration report : \n{}", report.c_str()));
}

void Calibration::calculateChartfoxCalibration(double k, double transformAngle, double tx, double ty, double aspectRatio) {
    LOGD(fmt::format("k={:9.9F}, t_a={:9.9F}, tx={:9.9F}, ty={:9.9F}, ", k, transformAngle, tx, ty));
    /* From the Chartfox Discord forum :
     * "Yeah we don't have any solid documentation on this yet but those parameters
     * define a transform from a point on the chart (defined by a ratio) and coordinates.
     *
     * To get the chart position for a geo coordinate pair (the inverse of this operation) you
     * essentially convert your coordinates to EPSG:3857, do inverse translation (with tx and ty),
     * inverse rotation (using rotation_angle) and inverse scaling. You can then
     * scale by the y-height in pixels of your chart to convert into pixel xy coordinates"
     *
     * The 0,0 origin of a Chartfox chart is bottom left.
     * Instead of top left for Avitab georeferenced charts.
     * Top left seems to come out as 0,-1 !?
     * The k scale value refers to the y-axis.
     * The x-axis then also needs to take into account the aspect ratio of the PDF
     */
    lePixelsToWorld.initialiseFromChartfoxP2W(k, transformAngle, tx, ty, aspectRatio);
    leWorldToPixels.initialiseFromChartfoxW2P(k, transformAngle, tx, ty, aspectRatio);
    northOffsetAngle = transformAngle * 180 / M_PI;
    if (checkNoNanCoefficients()) {
        isCalibrated = true;
    }

    if (isEnabled(logger::Logger::D)) {
        logDebugInfo();
    }
}

void Calibration::logDebugInfo() const {
    // Log reversed coefficients for equivalence check during development/debug/refactoring
    double ax, bx, cx,  ay, by, cy, axr, bxr, cxr, ayr, byr, cyr;
    LinearEquation leReversed;

    leReversed.calculateReverseCoeffs(lePixelsToWorld);
    leWorldToPixels.getCoeffs(ax, bx, cx, ay, by, cy);
    leReversed.getCoeffs(axr, bxr, cxr, ayr, byr, cyr);
    LOGD(fmt::format("leW2P          {:+4.10F}, {:+4.10F}, {:+4.10F},  {:+4.10F}, {:+4.10F}, {:+4.10F}",
            ax, bx, cx,  ay, by, cy));
    LOGD(fmt::format("leP2W reversed {:+4.10F}, {:+4.10F}, {:+4.10F},  {:+4.10F}, {:+4.10F}, {:+4.10F}",
            axr, bxr, cxr,  ayr, byr, cyr));

    leReversed.calculateReverseCoeffs(leWorldToPixels);
    lePixelsToWorld.getCoeffs(ax, bx, cx, ay, by, cy);
    leReversed.getCoeffs(axr, bxr, cxr, ayr, byr, cyr);
    LOGD(fmt::format("leW2P          {:+4.10F}, {:+4.10F}, {:+4.10F},  {:+4.10F}, {:+4.10F}, {:+4.10F}",
            ax, bx, cx,  ay, by, cy));
    LOGD(fmt::format("leP2W reversed {:+4.10F}, {:+4.10F}, {:+4.10F},  {:+4.10F}, {:+4.10F}, {:+4.10F}",
            axr, bxr, cxr,  ayr, byr, cyr));

    img::Point<double> p;
    world::Location w;
    LOGD(fmt::format("Corners P2W -> W2P:"));
    w = pixelsToWorld(0, 0);
    p = worldToPixels(w);
    LOGD(fmt::format(" 0, 0 -> {:9.9F}, {:9.9F} -> {:9.9F}, {:9.9F}", w.lonDegrees(), w.latDegrees(), p.x, p.y));
    w = pixelsToWorld(0, 1);
    p = worldToPixels(w);
    LOGD(fmt::format(" 0, 1 -> {:9.9F}, {:9.9F} -> {:9.9F}, {:9.9F}", w.lonDegrees(), w.latDegrees(), p.x, p.y));
    w = pixelsToWorld(1, 0);
    p = worldToPixels(w);
    LOGD(fmt::format(" 1, 0 -> {:9.9F}, {:9.9F} -> {:9.9F}, {:9.9F}", w.lonDegrees(), w.latDegrees(), p.x, p.y));
    w = pixelsToWorld(1, 1);
    p = worldToPixels(w);
    LOGD(fmt::format(" 1, 1 -> {:9.9F}, {:9.9F} -> {:9.9F}, {:9.9F}", w.lonDegrees(), w.latDegrees(), p.x, p.y));

    if (isChartfoxGeoreferenced) {
        return;
    }
    // Recalculate reference points
    w = pixelsToWorld(regX1, regY1);
    LOGD(fmt::format("reference 1 P2W  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regX1, regY1, regLoc1.lonDegrees(), regLoc1.latDegrees()));
    LOGD(fmt::format("computed    P2W  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regX1, regY1, w.lonDegrees(), w.latDegrees()));
    p = worldToPixels(regLoc1);
    LOGD(fmt::format("reference 1 W2P  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regLoc1.lonDegrees(), regLoc1.latDegrees(), regX1, regY1));
    LOGD(fmt::format("computed    W2P  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regLoc1.lonDegrees(), regLoc1.latDegrees(), p.x, p.y));

    w = pixelsToWorld(regX2, regY2);
    LOGD(fmt::format("reference 2 P2W  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regX2, regY2, regLoc2.lonDegrees(), regLoc2.latDegrees()));
    LOGD(fmt::format("computed    P2W  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regX2, regY2, w.lonDegrees(), w.latDegrees()));
    p = worldToPixels(regLoc2);
    LOGD(fmt::format("reference 2 W2P  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regLoc2.lonDegrees(), regLoc2.latDegrees(), regX2, regY2));
    LOGD(fmt::format("computed    W2P  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regLoc2.lonDegrees(), regLoc2.latDegrees(), p.x, p.y));

    if (!offsetAngleDefined) {
        w = pixelsToWorld(regX3, regY3);
        LOGD(fmt::format("reference 3 P2W  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regX3, regY3, regLoc3.lonDegrees(), regLoc3.latDegrees()));
        LOGD(fmt::format("computed    P2W  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regX3, regY3, w.lonDegrees(), w.latDegrees()));
        p = worldToPixels(regLoc3);
        LOGD(fmt::format("reference 3 W2P  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regLoc3.lonDegrees(), regLoc3.latDegrees(), regX3, regY3));
        LOGD(fmt::format("computed    W2P  {:4.6F}, {:4.6F} - > {:4.6F}, {:4.6F}", regLoc3.lonDegrees(), regLoc3.latDegrees(), p.x, p.y));
    }
}

bool Calibration::checkNoNanCoefficients() {
    // Check no NaN in any calibration coefficients
    if (lePixelsToWorld.hasNanCoeff() || leWorldToPixels.hasNanCoeff()) {
        LOGE(fmt::format("Unable to calibrate - linear equations have NaN coefficient"));
        LOGE(fmt::format("Maybe similar reference points ?"));
        report = "Calibration failed. See Avitab.log for further details";
        return false;
    } else {
        return true;
    }
}

bool Calibration::checkRefRecalculation() {
    // Check recalculation of reference points from world -> pixels
    // Useful during development/refactoring as a sanity check, but should pass during normal use.
    // If this goes wrong, it's more likely a programming/development/refactoring issue
    // (Checking pixels -> world is difficult to reliably automate, but verbose log shows info)
    img::Point<double> p;
    double ex1, ey1, ex2, ey2, ex3, ey3;
    p = worldToPixels(regLoc1);
    ex1 = std::abs(p.x - regX1);
    ey1 = std::abs(p.y - regY1);
    p = worldToPixels(regLoc2);
    ex2 = std::abs(p.x - regX2);
    ey2 = std::abs(p.y - regY2);
    if (!offsetAngleDefined) {
        p = worldToPixels(regLoc3);
        ex3 = std::abs(p.x - regX3);
        ey3 = std::abs(p.y - regY3);
    } else {
        ex3 = 0;
        ey3 = 0;
    }
    static const double ERR = 0.0001;
    if ((ex1 > ERR) || (ey1 > ERR) || (ex2 > ERR) || (ey2 > ERR) || (ex3 > ERR) || (ey3 > ERR)) {
        LOGE(fmt::format("Recalculation of reference World -> Pixels bad, submit Avitab.log and chart to devs"));
        report = "Calibration failed. See Avitab.log for further details";
        return false;
    } else {
        return true;
    }
}

bool Calibration::checkCornerRoundTrip() {
    // Sanity check round trip of corners :  pixels -> world -> pixels is OK
    // Useful during development/refactoring as a sanity check, but should pass during normal use.
    // If this goes wrong, it's more likely a programming/development/refactoring issue
    for (int x = 0; x <=1; x++) {
        for (int y = 0; y <=1; y++) {
            auto w = pixelsToWorld(x, y);
            auto p = worldToPixels(w);
            if ((std::abs(p.x - x) > 0.1) || (std::abs(p.y - y) > 0.1)) {
                LOGE(fmt::format("{},{} -> {:F},{:F} -> {:F},{:F}", x, y, w.lonDegrees(), w.latDegrees(), p.x, p.y));
                LOGE(fmt::format("Pixels -> World -> Pixels roundtrip is bad, submit Avitab.log and chart to devs"));
                report = "Calibration failed. See Avitab.log for further details";
                return false;
            }
        }
    }
    return true;
}

void Calibration::define2PAThirdVertex() {
    // If 2 points and angle, there's a 3rd undefined vertex, at a right angle,
    // that defines the calibration triangle. Rotate the 2 points first then
    // other 2 sides are horizontal and vertical to join 3rd vertex. There are 2 solutions
    // to this, but for our purposes, it doesn't matter which we use.
    auto p1r = rotate(regX1, regY1, northOffsetAngle);
    auto p2r = rotate(regX2, regY2, northOffsetAngle);
    auto p3r = rotate(p1r.first, p2r.second, -northOffsetAngle);
    regX3 = p3r.first;
    regY3 = p3r.second;
    LOGD(fmt::format("x, y = {:4.8F}, {:4.8F}", regX3, regY3));
}

double Calibration::getTriangleInnerAngleA(double a, double b, double c) const {
    // Given lengths of 3 sides of a triangle, what is the inner angle opposite length a
    return std::acos((std::pow(b, 2) + std::pow(c, 2) - std::pow(a, 2)) / (2 * b * c)) * 180 / M_PI;
}

double Calibration::getTriangleSmallestInnerAngle() const {
    // We want a fat triangle to get good calibration, best is equilateral with inner angles 60,60,60
    // Very thin triangles are bad, so what's the smallest inner angle in our calibration triangle
    double s1 = std::sqrt(std::pow((regX2 - regX3), 2) + std::pow((regY2 - regY3), 2));
    double s2 = std::sqrt(std::pow((regX1 - regX3), 2) + std::pow((regY1 - regY3), 2));
    double s3 = std::sqrt(std::pow((regX1 - regX2), 2) + std::pow((regY1 - regY2), 2));
    double a1 = getTriangleInnerAngleA(s1, s2, s3);
    double a2 = getTriangleInnerAngleA(s2, s1, s3);
    double a3 = getTriangleInnerAngleA(s3, s1, s2);
    double smallestAngle = std::min(a1, std::min(a2, a3));
    LOGD(fmt::format("sides = {:F} {:F} {:F}, angles {:F} {:F} {:F}, smallest {:F}", s1, s2, s3, a1, a2, a3, smallestAngle));
    return smallestAngle;
}

double Calibration::getTriangleArea() const {
    double area = std::abs(regX1 * (regY2 - regY3) + regX2 * (regY3 - regY1) + regX3 * (regY1 - regY2)) / 2;
    LOGD(fmt::format("area = {:F}", area));
    return area;
}

bool Calibration::checkTriangle() {
    // Check the fatness and area of the triangle formed by the 3 provided reference points
    // For 2 points + angle, a rotation is first performed to align north. A vertical and a horizontal
    // line then form a right angle triangle from the 2 provided reference points.
    report = "Calibration successful";
    double angle = getTriangleSmallestInnerAngle();
    double area = getTriangleArea();

    if (angle < RECOMMENDED_SMALLEST_ANGLE) {
        LOGE(fmt::format("Smallest inner angle in the calibration triangle is only {:F}",  angle));
        LOGE(fmt::format("Minimum value is {:F}", MINIMUM_SMALLEST_ANGLE));
        LOGE(fmt::format("Recommended value is at least {:F}", RECOMMENDED_SMALLEST_ANGLE));
        LOGE(fmt::format("Best value is {:F}, for equilateral triangle", BEST_SMALLEST_ANGLE));
        if (offsetAngleDefined) {
            LOGE(fmt::format("Note that with 2 points and an angle, the triangle is defined after chart rotation to align north"));
        }
        if (angle < MINIMUM_SMALLEST_ANGLE) {
            report = "Calibration failed. Triangle formed by reference points is too thin. See Avitab.log for further details";
            return false;
        } else {
            report = "Calibration may be inaccurate. Triangle formed by reference points may be too thin. See Avitab.log for further details";
        }
    }

    if (area < RECOMMENDED_AREA) {
        LOGE(fmt::format("Area of the calibration triangle is only {:F}", area));
        LOGE(fmt::format("Minimum value is {:F}", MINIMUM_AREA));
        LOGE(fmt::format("Recommended value is at least {:F}", RECOMMENDED_AREA));
        LOGE(fmt::format("Best value is {:F}, for corners of chart", BEST_AREA));
        if (area < MINIMUM_AREA) {
            report = "Calibration failed. Triangle formed by reference points is too small. See Avitab.log for further details";
            return false;
        } else {
            report = "Calibration may be inaccurate. Triangle formed by reference points may be too small. See Avitab.log for further details";
        }
    }

    return true;
}

img::Point<double> Calibration::worldToPixels(const world::Location &w) const {
    LOGD(fmt::format("lat,lon = {:9.9F}, {:9.9F}", w.latDegrees(), w.lonDegrees()));

    std::pair<double, double> yx;
    yx = isChartfoxGeoreferenced ? w.toEPSG3857() : w.toMercator();
    LOGD(fmt::format("x,y =     {:9.9F}, {:9.9F}", yx.second, yx.first));

    auto r = leWorldToPixels.getResult(yx.second, yx.first);
    double x = r.first;
    double y = r.second;

    LOGD(fmt::format("x,y =     {:9.9F},{:9.9F}", x, y));
    return img::Point<double>{x, y};
}

world::Location Calibration::pixelsToWorld(double x, double y) const {
    LOGD(fmt::format("x,y =     {:9.9F},{:9.9F}", x, y));

    auto r = lePixelsToWorld.getResult(x, y);
    double& lat = r.second;
    double& lon = r.first;
    LOGD(fmt::format("lat,lon = {:9.9F},{:9.9F}", lat, lon));

    world::Location w;
    if (isChartfoxGeoreferenced) {
        w = world::Location::fromEPSG3857(lat, lon);
    } else {
        w = world::Location::fromMercator(lat, lon);
    }

    LOGD(fmt::format("lat,lon = {:4.10F},{:4.10F}", lat, lon));
    return w;
}

int Calibration::getPreRotate() const {
    return preRotate;
}

double Calibration::getNorthOffset() const {
    return northOffsetAngle;
}

} /* namespace maps */
