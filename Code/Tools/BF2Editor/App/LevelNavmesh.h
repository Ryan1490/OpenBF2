// Code/Tools/BF2Editor/App/LevelNavmesh.h

// The bots' navigation mesh of the open level (docs/navmesh.md). The code is the game's own (NavmeshModel): it reads the level,
// makes the mesh and lays the changes made by hand over it, so what the view shows is what the bots walk on. The squares are
// made on other threads while the editor goes on; a change only makes again the squares it touches.
//
// Saved as two files of the level, which the game reads and never writes: AI/Navmesh.ai, the changes as console lines, and
// AIPathFinding/Navmesh.bin, the finished mesh with them in it. Neither holds anything of a gameplay layer: its flags, guns and combat
// area are laid over the mesh when the game loads it. Main thread only. Editor-only code (D3).
#ifndef BF2EDITOR_APP_LEVELNAVMESH_H
#define BF2EDITOR_APP_LEVELNAVMESH_H

#include "Framework/EditorConfig.h"

#include "AI/AIDLL/AI/Navmesh/NavmeshJobs.h"
#include "AI/AIDLL/AI/Navmesh/NavmeshModel.h"
#include "AI/AIInterface/BFKnowledge/BFNavmeshWorld.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace bf2editor
{

class EditorLevel;

// Something the maker of the level should look at before the bots do.
struct NavmeshIssue
{
    dice::hfe::Vec3 at;
    std::string     text;
    bool            isNew = false;      // not there when the mesh was opened: the changes since have brought it
    bool            isPlaced = true;    // `at` says where
};

// A way looked for from one place to another, as a bot would go.
struct NavmeshTrial
{
    struct Point { dice::hfe::Vec3 at; unsigned char crossing; };
    std::vector<Point> points;          // none when there is no way
    dice::hfe::Vec3    from, to;
    std::string        text;
};

class LevelNavmesh : private dice::hfe::ai::NavmeshModel
{
public:
    typedef dice::hfe::ai::NavmeshEdits NavmeshEdits;
    enum State { NoMesh, Making, Ready };

    explicit LevelNavmesh(EditorLevel& level);
    ~LevelNavmesh() override;

    // Once the level has loaded: the changes by hand it comes with.
    void open();
    // Its mesh: the level's own, else the one the game has kept for it, else a new one, made meanwhile. `again`: a new one
    // whatever there is.
    bool start(bool again, std::string& result);
    void cancel();
    // The level as it stands now: objects moved, ground raised, plants saved. Only what has changed is made again.
    bool refresh(std::string& result);
    double lastRead() const { return m_lastRead; }      // seconds reading the level has taken the last time
    // An object of the editor's own, 0 for none: the bots never meet it.
    void leaveOut(unsigned int object) { m_reader.without = object; }
    // Once a frame.
    void update();
    // Waits until nothing is left to make.
    void finish();

    State state() const { return m_state; }
    float progress() const;                             // 0 to 1, while it is made
    bool isBusy() const;                                // squares are made again
    std::string describe() const;

    // ---- changes by hand

    const NavmeshEdits& wanted() const { return m_wanted; }
    // As they read in AI/Navmesh.ai, one line to each.
    const std::vector<std::string>& editLines() const { return m_lines; }
    // What is wrong about such a line, nothing when it can be laid.
    std::string wrongWith(const std::string& line) const;
    static dice::hfe::Vec3 placeOf(const NavmeshEdits& edits, size_t rank, float& radius);
    static void remove(NavmeshEdits& edits, size_t rank);
    // The last one laid there, -1 for none.
    static int editAt(const NavmeshEdits& edits, const dice::hfe::Vec3& at);
    void setEdits(const NavmeshEdits& edits);
    bool changedSinceSave() const;

    // ---- checking

    // Flags and spawn points nobody gets to, changes that do nothing.
    const std::vector<NavmeshIssue>& check();
    const NavmeshTrial& tryWay(int body, const dice::hfe::Vec3& from, const dice::hfe::Vec3& to);
    // What they gave last, and whether the mesh has changed since the check.
    const std::vector<NavmeshIssue>& issues() const { return m_issues; }
    bool isChecked() const { return m_checked != 0 && m_checked == version(); }
    const NavmeshTrial& trial() const { return m_trial; }
    void forgetTrial() { m_trial = NavmeshTrial(); }

    // ---- saving

    // The two files. False with what is wrong when the game could not read them back: the very code that loads them there is
    // run on them here first.
    bool files(const std::string& oldLines, std::string& lines, std::string& mesh, std::string& wrong);
    void markSaved(bool withMesh);
    // The level has an AIPathFinding/Navmesh.bin already.
    bool hasOwnMesh() const { return m_hasOwn; }

    using NavmeshModel::nameOf;
    using NavmeshModel::settings;
    using NavmeshModel::store;
    using NavmeshModel::version;
    using NavmeshModel::zoneOfFlags;

protected:
    void write(const std::string& line) override;
    bool keepsPieces() const override { return true; }

private:
    struct Batch
    {
        Squares           squares;
        unsigned int      job;
        std::atomic<bool> done;
        Batch() : job(0), done(false) {}
    };
    typedef std::pair<int, int> SquareOf;       // its layer, and its rank in the grid of that layer

    void want(const NavmeshEdits& edits);
    float readSettings();
    bool readScene(std::string& wrong);
    void openWith(std::vector<dice::hfe::ai::NavmeshPiece>& pieces, const std::string& hasEdits);
    bool begin(bool again, std::string& result);
    bool reread(std::string& result);
    void step();
    void goBack();
    bool look(std::vector<NavmeshIssue>& issues);
    std::string lostSquares() const;
    void addLost(std::vector<dice::hfe::ai::NavmeshBox>& boxes) const;          // to be made once more
    void seek(int body, const dice::hfe::Vec3& from, const dice::hfe::Vec3& to);
    bool write(const std::string& oldLines, std::string& lines, std::string& mesh, std::string& wrong);
    // Runs that, and closes the mesh when there is no memory left for it: the changes by hand stay. False then.
    bool within(const std::function<void()>& what);
    void beginBatch();
    void endBatch();
    void layWays();
    void judge();
    NavmeshEdits all() const;
    std::string keptName() const;
    void flushLog();

    EditorLevel&                                m_level;
    dice::hfe::ai::BFNavmeshWorld               m_reader;
    State                                       m_state;
    NavmeshEdits                                m_wanted;
    std::string                                 m_wantedLines;          // the same as they are written
    std::vector<std::string>                    m_lines;
    std::string                                 m_savedLines;           // the changes as the level's file has them
    std::string                                 m_modLines;             // those the mod's AI files have for all its levels
    bool                                        m_hasOwn, m_meshChanged;
    std::string                                 m_made;                 // how the mesh came about, for describe()

    std::vector<dice::hfe::ai::NavmeshPiece>    m_pieces;               // what the stores hold, without the ways laid over it
    std::vector<dice::hfe::ai::NavmeshBox>      m_boxes;                // where squares have to be made again
    std::set<SquareOf>                          m_lost;                 // those that could not be: they are what they were before
    bool                                        m_waysChanged;
    std::shared_ptr<Batch>                      m_batch;
    dice::hfe::ai::NavmeshWorker                m_worker;
    std::set<std::string>                       m_before;               // the problems there were when it was opened
    std::vector<NavmeshIssue>                   m_issues;
    unsigned int                                m_checked;              // the version of the mesh they are about
    NavmeshTrial                                m_trial;

    // While it is made.
    std::thread                                 m_thread;
    std::atomic<int>                            m_done, m_count;
    std::atomic<bool>                           m_stops, m_finished;
    bool                                        m_good, m_whole;
    std::vector<dice::hfe::ai::NavmeshPiece>    m_new;
    std::vector<unsigned char>                  m_newBytes;
    double                                      m_seconds;
    // The one there was before, for whoever gives up.
    std::string                                 m_oldMade, m_oldEdits;
    std::vector<dice::hfe::ai::NavmeshBox>      m_oldBoxes;
    bool                                        m_oldChanged;

    double                                      m_lastRead;
    std::mutex                                  m_logLock;
    std::vector<std::string>                    m_logLines;
    bool                                        m_quiet;
};

} // namespace bf2editor

#endif // BF2EDITOR_APP_LEVELNAVMESH_H
