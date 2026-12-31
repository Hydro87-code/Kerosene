// The simulator's hands for feature_test.cpp: sim.cpp fills these in.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace featsim {
struct Tally { long items = 0, texts = 0, polys = 0, polyRows = 0, masks = 0; };  // what the overlay was asked to draw
extern Tally g_tally;
void poly(const float* xy, int n, uint32_t c);
void maskOn(const uint8_t*, int, int);
void maskOff();
int padKind();
const char* layerName();
struct Harness {
    std::function<void(int)> frames;
    std::function<void(int)> pad;       // the buttons held from the next frame (XInput bits)
    std::function<void()> toggleMenu;   // RB + d-pad left
    std::function<bool(const std::string&)> select;  // the row, with the d-pad
    std::function<std::string()> selected;
    std::function<void(bool)> vehicle;
    std::function<void(const std::string&)> car;  // sit in this model
    std::function<std::map<uint64_t, uint32_t>()> others;  // the vehicles there are besides yours, and the preset on each (0: none)
    std::function<int(uint64_t)> seen;            // one of them: 1 it shows and can't be touched, 0 not
    std::function<bool(uint64_t, float (&)[3])> where;  // where one is; 0: yours
    std::function<void(float yaw, float pitch)> look;  // the camera, in degrees
    std::function<void(float x, float y)> parked;  // somebody's car, there
    std::function<void(float x, float y, float speed)> drive;  // yours, there, at this speed
    std::function<void(const std::string& model, float halfWid, float halfLen)> size;  // a model the game knows, this big
    std::function<std::string(uint64_t)> phoneCard;  // the picture the ScooterBros card shows for a model
    std::function<void(const std::string& model)> animal;  // a ped model the game knows
    std::function<void(bool)> whole;  // the game makes a vehicle whole from a preset
    std::function<uint32_t()> preset;  // the one on your vehicle
    // The Mod Shop: the slot each part goes in, the parts the game takes on your car, and what's in a slot of it
    std::function<void(const std::map<uint32_t, uint32_t>& slots, const std::set<uint32_t>& takes)> shop;
    std::function<void(uint32_t kit)> parts;  // the parts on a car can be read, and its mod kit is this one
    std::function<uint64_t(const std::string& model, float x, float y, bool driven, int free)> stands;  // a vehicle there; driven: free passenger seats
    std::function<void()> cleared;  // no vehicle anywhere
    std::function<uint64_t()> yours;  // the vehicle you're in, 0: none
    std::function<bool()> stolen;
    std::function<void()> newYou;  // another ped is you, as after a load
    std::function<void(int seconds)> clock;  // the game's clock on (or back)
    std::function<void(const std::vector<std::pair<std::string, uint32_t>>& cars, bool console)> garage;  // model, record, a car a spot; console: only the item's data says which record
    std::function<bool(uint32_t record, const std::string& model, bool damage)> stored;  // the record holds this
    std::function<void(bool other)> twin;  // a second garage, of the same property or of another
    std::function<void(const std::string& model, uint32_t record, int spot, float away)> out;  // a car of yours outside, the spot it's from and how far it stands (-1: not there); beside it another of its model
    std::function<std::pair<bool, bool>()> outThere;  // are they still
    std::function<void(bool)> isOut;  // the car you're in is that one
    std::function<int()> inTwin;  // vehicles in it
    std::function<std::string()> entries;  // the garage's spots: the model an entry is of and the record it's for, "-" a free one
    std::function<void(int types, int kind, int from, int how, bool drop)> requests;  // how the game takes them (sim.cpp, g_simTxBad)
    std::function<void(int way)> vaultDoor;  // one near you that opens this way (1, 2; 0: never); -1: none
    std::function<int()> records;
    std::function<std::vector<float>()> speed;  // your vehicle's, as last set: x, y, z
    std::function<void(float x, float y, float z)> put;  // your vehicle, moved there
    std::function<std::vector<float>()> turned;  // your vehicle's nose up, roll and heading
    std::function<void(bool)> airborne;
    std::function<int(const std::string& name)> last;  // the on / off of the last call of a native on your vehicle, -1: none
    std::function<void(const std::string& model, bool none)> noItem;
    std::function<void(bool on)> registered;  // the game has the car as yours
    std::function<uint32_t(uint32_t slot, int64_t put)> fitted;  // put >= 0: there from the start
    std::function<int(const std::string& name, uint32_t value)> count;  // calls of a native with this value as its on / off
    std::function<std::vector<uint64_t>()> people;  // everyone but you
    std::function<size_t()> calls, cells;
    std::function<void(std::map<std::string, int>&)> callCounts;
    std::function<void(bool, const std::string&)> check;
    std::function<void(const std::string&)> shot;  // the frame's drawing to <root>/<name>.txt
    std::function<uint32_t()> blocked;
    std::function<void(int, bool)> key;  // what the loader types (its on-screen keyboard's text arrives as keys)
    std::function<void(int lx, int ly, int rx, int ry, int lt, int rt)> sticks;
    std::function<std::set<uint32_t>()> off;  // one more frame, and the game actions switched off in it
    std::vector<std::string>* notes = nullptr;
    std::vector<std::string>* logs = nullptr;
    std::string root;
};
}  // namespace featsim
bool featureTest(const std::string& what, featsim::Harness& h);
