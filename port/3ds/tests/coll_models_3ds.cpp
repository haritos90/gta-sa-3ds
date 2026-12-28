// Compare the shortened path of CCollision::ProcessColModels with the original one, over many pairs of models:
// - both are cut out of Collision.cpp, which needs the whole game to compile
// - the models are made up here, by hand or at random, and hold nothing of the game's data
#include "coll_models_3ds.h"

#include "Collision/ColTriangle.h"
#include "Collision/Collision.h"
#include "Collision/StoredCollPoly.h"
#include "Core/SurfaceTable.h"
#include "Maths/Maths.h"
#include "RwStuff/MemoryMgr.h"
#include "coll_select_3ds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

// Turned on for the original path
bool portCollAbOff;

#include "coll_models_data_source.inc"
#include "coll_models_source.inc"

uint32 CCollision::ms_iProcessLineNumCrossings;

void CCollision::CalculateTrianglePlanes(CCollisionData *pColData)
{
    if (pColData->m_nNoOfTriangles && !pColData->m_pTrianglePlaneArray)
        pColData->CalculateTrianglePlanes();
}

void CCollision::CalculateTrianglePlanes(CColModel *pModel)
{
    CalculateTrianglePlanes(pModel->GetCollisionData());
}

CColModel::~CColModel() {}
SurfaceInfos_c g_surfaceInfos;
SurfaceInfos_c::SurfaceInfos_c() {}
SurfaceInfos_c::~SurfaceInfos_c() {}
bool8 SurfaceInfos_c::IsSeeThrough(uint32) { return false; }
bool8 SurfaceInfos_c::IsShootThrough(uint32) { return false; }
void *CMemoryMgr::Malloc(size_t size, uint32) { return malloc(size); }
void CMemoryMgr::Free(void *pMem) { free(pMem); }
RwBool RwMatrixDestroy(RwMatrix *) { return TRUE; }
RwMatrix *RwMatrixUpdate(RwMatrix *matrix) { return matrix; }

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

const int NUM_WHEELS = 4;

unsigned int randomState = 20041026u;

float Random(float low, float high)
{
    randomState = randomState * 1664525u + 1013904223u;
    return low + (high - low) * ((randomState >> 8) / 16777216.0f);
}

int RandomInt(int low, int high)
{
    return low + (int)Random(0.0f, high - low + 0.999f);
}

CVector RandomVector(const CVector &size)
{
    float x = Random(-size.x, size.x);
    float y = Random(-size.y, size.y);
    return CVector(x, y, Random(-size.z, size.z));
}

// A collision model that owns its parts
struct Shape
{
    CColModel model;
    CCollisionData data;
    CMatrix matrix;
    std::vector<CColSphere> spheres;
    std::vector<CColBox> boxes;
    std::vector<CColLine> lines;
    std::vector<CColDisk> disks;
    std::vector<CollisionVector> vertices;
    std::vector<CColTriangle> triangles;
    // Sections lie before the triangles, with their count between the two
    std::vector<CColModelSection> sections;
    std::vector<int32> triangleData;
    float suspension[NUM_WHEELS];

    void AddSphere(float x, float y, float z, float radius, int piece)
    {
        CColSphere sphere;
        memset((void *)&sphere, 0, sizeof(sphere));
        sphere.m_vecCentre = CVector(x, y, z);
        sphere.m_fRadius = radius;
        sphere.m_data.m_nSurfaceType = 63;
        sphere.m_data.m_nPieceType = piece;
        sphere.m_data.m_lighting = spheres.size();
        spheres.push_back(sphere);
    }

    void AddBox(const CVector &low, const CVector &high)
    {
        CColBox box;
        memset((void *)&box, 0, sizeof(box));
        box.m_vecMin = low;
        box.m_vecMax = high;
        box.m_data.m_nSurfaceType = 7;
        box.m_data.m_lighting = boxes.size();
        boxes.push_back(box);
    }

    void AddWheel(float x, float y, float z, float radius)
    {
        CColDisk disk;
        memset((void *)&disk, 0, sizeof(disk));
        disk.m_vecCentre = CVector(x, y, z);
        disk.m_fRadius = radius;
        disk.m_vecThickness = CVector(x < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f);
        disk.m_fThickness = radius * 0.6f;
        disk.m_data.m_nPieceType = COLPOINT_PIECETYPE_FRONTLEFTWHEEL + disks.size();
        disk.m_data.m_lighting = 0xff;
        suspension[disks.size()] = z;
        disks.push_back(disk);
    }

    void AddLine(float x, float y, float top, float bottom)
    {
        CColLine line;
        memset((void *)&line, 0, sizeof(line));
        line.m_vecStart = CVector(x, y, top);
        line.m_vecEnd = CVector(x, y, bottom);
        lines.push_back(line);
    }

    void AddTriangle(const CVector &a, const CVector &b, const CVector &c)
    {
        const CVector corners[] = {a, b, c};
        CColTriangle triangle;
        triangle.Set(vertices.size(), vertices.size() + 1, vertices.size() + 2, 20 + triangles.size() % 20, 0x48);
        for (int i = 0; i < 3; i++)
        {
            CollisionVector vertex;
            CompressTranslationVector(vertex, corners[i]);
            vertices.push_back(vertex);
        }
        triangles.push_back(triangle);
    }

    void AddQuad(const CVector &corner, const CVector &along, const CVector &across)
    {
        AddTriangle(corner, corner + along, corner + across);
        AddTriangle(corner + along, corner + along + across, corner + across);
    }

    static void Widen(CBox &box, const CVector &point, float radius)
    {
        const CVector reach(radius, radius, radius);
        const CVector low = point - reach, high = point + reach;
        box.m_vecMin = CVector(MIN(box.m_vecMin.x, low.x), MIN(box.m_vecMin.y, low.y), MIN(box.m_vecMin.z, low.z));
        box.m_vecMax = CVector(MAX(box.m_vecMax.x, high.x), MAX(box.m_vecMax.y, high.y), MAX(box.m_vecMax.z, high.z));
    }

    // Gives the parts to the model and puts the bounds about them, or a share of the way there
    void Finish(int sectionSize, bool centred, float share)
    {
        CBox bounds;
        bounds.m_vecMin = CVector(1.0e9f, 1.0e9f, 1.0e9f);
        bounds.m_vecMax = CVector(-1.0e9f, -1.0e9f, -1.0e9f);
        for (size_t i = 0; i < spheres.size(); i++)
            Widen(bounds, spheres[i].m_vecCentre, spheres[i].m_fRadius);
        for (size_t i = 0; i < disks.size(); i++)
            Widen(bounds, disks[i].m_vecCentre, disks[i].m_fRadius);
        for (size_t i = 0; i < boxes.size(); i++)
        {
            Widen(bounds, boxes[i].m_vecMin, 0.0f);
            Widen(bounds, boxes[i].m_vecMax, 0.0f);
        }
        for (size_t i = 0; i < vertices.size(); i++)
        {
            CVector point;
            DecompressTranslationVector(point, vertices[i]);
            Widen(bounds, point, 0.0f);
        }
        bounds.m_vecMin = bounds.m_vecMin * share;
        bounds.m_vecMax = bounds.m_vecMax * share;
        model.GetBoundBox() = bounds;
        CVector centre = (bounds.m_vecMin + bounds.m_vecMax) * 0.5f;
        if (centred)
            centre = CVector(0.0f, 0.0f, 0.0f);
        const CVector far(MAX(bounds.m_vecMax.x - centre.x, centre.x - bounds.m_vecMin.x),
                          MAX(bounds.m_vecMax.y - centre.y, centre.y - bounds.m_vecMin.y),
                          MAX(bounds.m_vecMax.z - centre.z, centre.z - bounds.m_vecMin.z));
        model.SetBoundOffset(centre);
        model.SetBoundRadius(far.Magnitude());

        data.m_nNoOfSpheres = spheres.size();
        data.m_pSphereArray = spheres.data();
        data.m_nNoOfBoxes = boxes.size();
        data.m_pBoxArray = boxes.data();
        data.m_pTriCompressedVectorArray = vertices.data();
        if (disks.empty())
        {
            data.m_nNoOfLines = lines.size();
            data.m_pLineArray = lines.data();
        }
        else
        {
            data.m_useDisksNotLines = true;
            data.m_nNoOfDisks = disks.size();
            data.m_pDiskArray = disks.data();
        }
        FinishTriangles(sectionSize);
        model.m_pColData = &data;
    }

    void FinishTriangles(int sectionSize)
    {
        for (size_t first = 0; sectionSize && first < triangles.size(); first += sectionSize)
        {
            CColModelSection section;
            section.startIndex = first;
            section.endIndex = MIN(first + sectionSize, triangles.size()) - 1;
            section.bb.m_vecMin = CVector(1.0e9f, 1.0e9f, 1.0e9f);
            section.bb.m_vecMax = CVector(-1.0e9f, -1.0e9f, -1.0e9f);
            for (int i = section.startIndex * 3; i < (section.endIndex + 1) * 3; i++)
            {
                CVector point;
                DecompressTranslationVector(point, vertices[i]);
                Widen(section.bb, point, 0.0f);
            }
            sections.push_back(section);
        }
        const size_t before = sections.size() * sizeof(CColModelSection) / sizeof(int32) + 1;
        triangleData.resize(before + (triangles.size() * sizeof(CColTriangle)) / sizeof(int32) + 1);
        for (size_t i = 0; i < sections.size(); i++)
            memcpy((void *)((CColModelSection *)&triangleData[before - 1] - 1 - i), &sections[i], sizeof(sections[i]));
        triangleData[before - 1] = sections.size();
        if (!triangles.empty())
            memcpy(&triangleData[before], triangles.data(), triangles.size() * sizeof(CColTriangle));
        data.m_nNoOfTriangles = triangles.size();
        data.m_pTriangleArray = (CColTriangle *)&triangleData[before];
        data.m_useColModelSections = !sections.empty();
    }

    void ResetWheels()
    {
        for (size_t i = 0; i < disks.size(); i++)
            disks[i].m_vecCentre.z = suspension[i];
    }

    void AddBoxFaces(const CVector &low, const CVector &high)
    {
        const CVector size = high - low;
        const CVector x(size.x, 0.0f, 0.0f), y(0.0f, size.y, 0.0f), z(0.0f, 0.0f, size.z);
        AddQuad(low, y, x);
        AddQuad(low, x, z);
        AddQuad(low, z, y);
        AddQuad(high, x * -1.0f, y * -1.0f);
        AddQuad(high, z * -1.0f, x * -1.0f);
        AddQuad(high, y * -1.0f, z * -1.0f);
    }
};

// A truck on four large wheels: a body of spheres high above the ground, between and over the wheels
void MakeTruck(Shape &shape, float scale, int spheres, bool faces)
{
    static const float body[][4] = {{-0.7f, 2.3f, 0.3f, 0.45f}, {0.7f, 2.3f, 0.3f, 0.45f},  {-0.7f, -2.4f, 0.3f, 0.45f},
                                    {0.7f, -2.4f, 0.3f, 0.45f}, {0.0f, 1.4f, 0.4f, 0.75f},  {-0.6f, 0.4f, 0.5f, 0.6f},
                                    {0.6f, 0.4f, 0.5f, 0.6f},   {0.0f, -0.2f, 1.1f, 0.65f}, {-0.6f, -1.1f, 0.4f, 0.6f},
                                    {0.6f, -1.1f, 0.4f, 0.6f},  {0.0f, -1.7f, 0.5f, 0.7f},  {0.0f, 2.4f, 0.0f, 0.35f}};
    for (int i = 0; i < spheres; i++)
        shape.AddSphere(body[i][0] * scale, body[i][1] * scale, body[i][2] * scale, body[i][3] * scale, i % 5);
    if (faces)
        shape.AddBoxFaces(CVector(-0.9f, -2.5f, 0.1f) * scale, CVector(0.9f, 2.5f, 0.8f) * scale);
    // Front left, rear left, front right, rear right
    for (int i = 0; i < NUM_WHEELS; i++)
        shape.AddWheel((i < 2 ? -1.2f : 1.2f) * scale, (i & 1 ? -1.6f : 1.6f) * scale, -0.5f * scale, 0.85f * scale);
    shape.Finish(0, true, 1.0f);
}

void MakeCar(Shape &shape, int spheres, bool box, bool faces)
{
    for (int i = 0; i < spheres; i++)
        shape.AddSphere((i & 1 ? 0.55f : -0.55f), 2.1f - 4.2f * i / (spheres - 1), Random(-0.2f, 0.4f),
                        Random(0.3f, 0.6f), i % 19);
    if (box)
        shape.AddBox(CVector(-0.95f, -2.2f, -0.25f), CVector(0.95f, 2.2f, 0.3f));
    if (faces)
    {
        shape.AddBoxFaces(CVector(-0.95f, -2.2f, -0.25f), CVector(0.95f, 2.2f, 0.3f));
        shape.AddBoxFaces(CVector(-0.75f, -1.2f, 0.3f), CVector(0.75f, 0.7f, 0.85f));
    }
    for (int i = 0; i < NUM_WHEELS; i++)
        shape.AddLine(i < 2 ? -0.8f : 0.8f, i & 1 ? -1.3f : 1.3f, 0.1f, -0.7f);
    shape.Finish(0, RandomInt(0, 1), 1.0f);
}

void MakeGround(Shape &shape, int steps, float step, float rough, int sectionSize)
{
    std::vector<float> heights((steps + 1) * (steps + 1));
    for (size_t i = 0; i < heights.size(); i++)
        heights[i] = Random(-rough, rough);
    for (int y = 0; y < steps; y++)
        for (int x = 0; x < steps; x++)
        {
            CVector corner[4];
            for (int i = 0; i < 4; i++)
            {
                const int cornerX = x + (i & 1), cornerY = y + (i >> 1);
                corner[i] = CVector((cornerX - steps * 0.5f) * step, (cornerY - steps * 0.5f) * step,
                                    heights[cornerY * (steps + 1) + cornerX]);
            }
            shape.AddTriangle(corner[0], corner[2], corner[1]);
            shape.AddTriangle(corner[1], corner[2], corner[3]);
        }
    shape.AddBox(CVector(-1.0f, -1.0f, -0.5f), CVector(1.0f, 1.0f, 1.5f));
    shape.Finish(sectionSize, false, 1.0f);
}

void MakeAny(Shape &shape)
{
    const CVector size(Random(0.3f, 4.0f), Random(0.3f, 6.0f), Random(0.3f, 3.0f));
    const float largest = MAX(size.x, MAX(size.y, size.z));
    const int spheres = RandomInt(0, 3) ? RandomInt(1, 24) : 0;
    for (int i = 0; i < spheres; i++)
    {
        const CVector centre = RandomVector(size);
        shape.AddSphere(centre.x, centre.y, centre.z, Random(0.05f, 0.35f) * largest, RandomInt(0, 19));
    }
    for (int i = RandomInt(0, 1) ? RandomInt(1, 6) : 0; i > 0; i--)
    {
        const CVector centre = RandomVector(size), half(Random(0.05f, 2.0f), Random(0.05f, 2.0f), Random(0.05f, 2.0f));
        shape.AddBox(centre - half, centre + half);
    }
    for (int i = RandomInt(0, 1) ? RandomInt(1, 80) : 0; i > 0; i--)
    {
        const CVector corner = RandomVector(size);
        shape.AddTriangle(corner, corner + RandomVector(size), corner + RandomVector(size));
    }
    if (shape.spheres.empty() && shape.boxes.empty() && shape.triangles.empty())
        shape.AddSphere(0.0f, 0.0f, 0.0f, size.x, 0);
    const int wheels = RandomInt(0, 2);
    for (int i = 0; wheels == 1 && i < NUM_WHEELS; i++)
        shape.AddWheel(i < 2 ? -size.x : size.x, i & 1 ? -size.y : size.y, Random(-size.z, 0.0f), Random(0.3f, 1.2f));
    for (int i = 0; wheels == 2 && i < NUM_WHEELS; i++)
        shape.AddLine(i < 2 ? -size.x : size.x, i & 1 ? -size.y : size.y, Random(0.0f, 1.0f), Random(-3.0f, -0.1f));
    // Bounds of the game's own models need not reach about every part
    shape.Finish(RandomInt(0, 1) ? RandomInt(4, 30) : 0, RandomInt(0, 1), Random(0.0f, 1.0f) < 0.3f ? 0.8f : 1.0f);
}

struct Result
{
    int32 count;
    CColPoint points[MAX_COLLISION_POINTS];
    CColPoint linePoints[NUM_WHEELS];
    float ratios[NUM_WHEELS];
    float wheels[NUM_WHEELS];
};

enum Path { SHORTENED, ORIGINAL_PATH, ORIGINAL_TEXT };

void Run(Result &result, Path path, Shape &a, Shape &b, bool all, const float *ratios)
{
    memset((void *)&result, 0, sizeof(result));
    memcpy(result.ratios, ratios, sizeof(result.ratios));
    a.ResetWheels();
    b.ResetWheels();
    portCollAbOff = path != SHORTENED;
    result.count = (path == ORIGINAL_TEXT ? OriginalProcessColModels : CCollision::ProcessColModels)(
        a.matrix, a.model, b.matrix, b.model, result.points, result.linePoints, result.ratios, all);
    // The pass over wheels keeps their height in the model
    for (size_t i = 0; i < a.disks.size(); i++)
        result.wheels[i] = a.disks[i].m_vecCentre.z;
}

// Equal numbers, or the same bits: the PC text gives a zero another sign in places
bool SameVector(CVector &a, CVector &b, bool bits)
{
    return bits ? memcmp(&a, &b, sizeof(CVector)) == 0 : a.x == b.x && a.y == b.y && a.z == b.z;
}

bool SamePoint(CColPoint &a, CColPoint &b, bool bits)
{
    const ColData dataA[] = {a.GetDataA(), a.GetDataB()}, dataB[] = {b.GetDataA(), b.GetDataB()};
    return SameVector(a.GetPosition(), b.GetPosition(), bits) && SameVector(a.GetNormal(), b.GetNormal(), bits) &&
           a.GetDepth() == b.GetDepth() && memcmp(dataA, dataB, sizeof(dataA)) == 0;
}

bool SamePoints(Result &a, Result &b, bool bits)
{
    if (a.count != b.count)
        return false;
    for (int32 i = 0; i < a.count; i++)
        if (!SamePoint(a.points[i], b.points[i], bits))
            return false;
    return true;
}

bool SameWheels(Result &a, Result &b)
{
    for (int i = 0; i < NUM_WHEELS; i++)
        if (!SamePoint(a.linePoints[i], b.linePoints[i], true))
            return false;
    return memcmp(a.ratios, b.ratios, sizeof(a.ratios)) == 0 && memcmp(a.wheels, b.wheels, sizeof(a.wheels)) == 0;
}

struct Tally
{
    int pairs, touching, contacts, wheelHits, otherCount, otherPoints, otherWheels, otherText;
} tally;

// Compares one pair. The shortened path goes first, so that lists kept between calls hold another pair's values.
void Compare(Shape &a, Shape &b, bool all)
{
    float ratios[NUM_WHEELS];
    for (int i = 0; i < NUM_WHEELS; i++)
        ratios[i] = a.disks.empty() ? 1.0f : a.suspension[i] - Random(0.0f, 0.3f);
    static Result shortened, path, text;
    Run(shortened, SHORTENED, a, b, all, ratios);
    Run(path, ORIGINAL_PATH, a, b, all, ratios);
    Run(text, ORIGINAL_TEXT, a, b, all, ratios);

    tally.pairs++;
    tally.touching += path.count > 0;
    tally.contacts += path.count;
    for (int i = 0; i < NUM_WHEELS; i++)
        tally.wheelHits += path.ratios[i] != ratios[i] && path.ratios[i] > -1.0e7f;
    if (shortened.count != path.count)
        tally.otherCount++;
    else if (!SamePoints(shortened, path, true))
        tally.otherPoints++;
    tally.otherWheels += !SameWheels(shortened, path);
    tally.otherText += !SamePoints(path, text, false);
}

void Report(const char *name)
{
    printf("%-34s %6d pairs, %6d touch, %7d contacts, %6d wheel hits; other count %d, other points %d, "
           "other wheels %d; path and PC text differ %d\n",
           name, tally.pairs, tally.touching, tally.contacts, tally.wheelHits, tally.otherCount, tally.otherPoints,
           tally.otherWheels, tally.otherText);
    CHECK(tally.touching > tally.pairs / 50);
    CHECK(tally.otherCount == 0);
    CHECK(tally.otherPoints == 0);
    CHECK(tally.otherWheels == 0);
    CHECK(tally.otherText == 0);
    memset(&tally, 0, sizeof(tally));
}

// Puts b beside, over or into a, somewhere on the map
void Place(Shape &a, Shape &b, float reach)
{
    const float turn = Random(0.0f, 1.0f) < 0.3f ? 3.1f : 0.25f;
    a.matrix.SetRotate(Random(-turn, turn), Random(-turn, turn), Random(-3.1f, 3.1f));
    b.matrix.SetRotate(Random(-turn, turn), Random(-turn, turn), Random(-3.1f, 3.1f));
    a.matrix.GetTranslate() = RandomVector(CVector(3000.0f, 3000.0f, 60.0f));
    b.matrix.GetTranslate() = a.matrix.GetTranslate() + RandomVector(CVector(reach, reach, reach * 0.4f));
}

void Pair(Shape &a, Shape &b, float reach)
{
    Place(a, b, reach);
    Compare(a, b, false);
    Compare(b, a, true);
}

// The truck of the hand-made list between two unlike pairs, moved over and beside each car
void TestTrucks()
{
    static Shape trucks[4], cars[6], posts[3];
    MakeTruck(trucks[0], 1.0f, 12, false);
    MakeTruck(trucks[1], 1.0f, 12, true);
    MakeTruck(trucks[2], 1.15f, 8, true);
    MakeTruck(trucks[3], 0.8f, 5, false);
    for (int i = 0; i < 6; i++)
        MakeCar(cars[i], 6 + i * 2, i % 3 != 1, i % 3 != 0);
    posts[0].AddBox(CVector(-0.15f, -0.15f, -2.0f), CVector(0.15f, 0.15f, 2.0f));
    posts[1].AddBoxFaces(CVector(-0.5f, -0.5f, -1.0f), CVector(0.5f, 0.5f, 1.0f));
    posts[2].AddBox(CVector(-3.0f, -0.1f, -1.0f), CVector(3.0f, 0.1f, 1.0f));
    for (int i = 0; i < 3; i++)
        posts[i].Finish(0, true, 1.0f);

    for (int i = 0; i < 20000; i++)
    {
        Shape &truck = trucks[i % 4];
        Shape &other = i % 3 == 2 ? posts[RandomInt(0, 2)] : cars[RandomInt(0, 5)];
        Pair(other, truck, 3.0f);
        if (i % 8 == 0)
        {
            Shape &second = trucks[(i / 8 + i % 4 + 1) % 4];
            if (&second != &truck)
                Pair(truck, second, 3.0f);
        }
    }
    Report("trucks with cars and posts");
}

// One mover's small steps, for which the shortened path keeps lists of triangles
void TestMoving()
{
    static Shape grounds[4], movers[4];
    MakeGround(grounds[0], 8, 6.0f, 0.4f, 0);
    MakeGround(grounds[1], 16, 4.0f, 0.8f, 32);
    MakeGround(grounds[2], 12, 9.0f, 2.0f, 12);
    MakeGround(grounds[3], 20, 1.5f, 0.4f, 20);
    MakeTruck(movers[0], 1.0f, 12, false);
    MakeTruck(movers[1], 1.0f, 8, true);
    MakeCar(movers[2], 10, true, true);
    MakeCar(movers[3], 14, false, false);
    for (int i = 0; i < 400; i++)
    {
        Shape &ground = grounds[i % 4];
        Shape &mover = movers[RandomInt(0, 3)];
        ground.matrix.SetRotate(0.0f, 0.0f, Random(-3.1f, 3.1f));
        ground.matrix.GetTranslate() = RandomVector(CVector(3000.0f, 3000.0f, 60.0f));
        mover.matrix.SetRotate(Random(-0.1f, 0.1f), Random(-0.1f, 0.1f), Random(-3.1f, 3.1f));
        mover.matrix.GetTranslate() = ground.matrix.GetTranslate() + RandomVector(CVector(20.0f, 20.0f, 0.5f));
        const CVector step = RandomVector(CVector(0.3f, 0.3f, 0.05f));
        for (int j = 0; j < 60; j++)
        {
            mover.matrix.GetTranslate() += step;
            Compare(mover, ground, j & 1);
            // An unrelated pair of the same frame
            if (j % 5 == 0)
                Compare(movers[(i + 1) % 4], ground, false);
        }
        if (i % 10 == 0)
            ground.data.RemoveTrianglePlanes();
    }
    Report("movers over uneven ground");
}

void TestAny()
{
    const int NUM_SHAPES = 400;
    std::vector<Shape *> shapes;
    for (int i = 0; i < NUM_SHAPES; i++)
    {
        shapes.push_back(new Shape);
        MakeAny(*shapes.back());
    }
    for (int i = 0; i < 50000; i++)
    {
        Shape &a = *shapes[RandomInt(0, NUM_SHAPES - 1)];
        Shape &b = *shapes[RandomInt(0, NUM_SHAPES - 1)];
        if (&a != &b)
            Pair(a, b, Random(0.5f, 8.0f));
    }
    Report("random models");
    for (int i = 0; i < NUM_SHAPES; i++)
        delete shapes[i];
}

}  // namespace

int main()
{
    TestTrucks();
    TestMoving();
    TestAny();
    if (failures)
        printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
