# games

| game | title id | players | how | where | state |
|---|---|---|---|---|---|
| timesplitters: future perfect | `45410066` | 2, story co-op | lockstep | [timesplitters-dx](https://github.com/JizzyRivers/timesplitters-dx) | first level done on a real xbox, explosions n all. level 2 on a real one is next |
| gauntlet: dark legacy | - | up to 4 | not decided | nowhere yet | wishlist, see below |

big props to [nrgst183](https://github.com/nrgst183) for the [timesplitters fp xbox decomp](https://github.com/nrgst183/timesplitters-fp-xbox-decomp). thats what makes the first one possible, go star it

## how the repos fit together

- **this repo** is the stuff every game shares: library, relay, protocol, docs. nothin in here knows what a timesplitter is
- **every game gets its own repo**, named like `timesplitters-dx`. menus, hooks, patches n game bugs live there
- a game repo carries this one as a git submodule in `netplay/`, pinned to a **tag**. so a change here cant break a game that was workin, u move the tag when ur ready

why not one giant repo: every game has a different decomp, different build tools, different licence situation n different people workin on it. n a relay owner dont wanna download 5 games to run one node file

## versions

- library releases are tags here, `v0.1.0` n so on
- the wire protocol has its own number (its 1 rn). one public relay serves games on different library versions, so the server keeps talkin protocol 1 for as long as games use it. dont break it

## add a game

1. is there a decomp of the **xbox** version? it dont have to be finished, u need the controller reading, the main loop, the random numbers n the level start
2. does the game already have split screen co-op? then its lockstep: every xbox runs the whole game n only the buttons get sent. if not, the host runs it n sends what changed, thats a lot more work per game
3. before any network: same save, same recorded buttons, two copies, compare checksums every update. if they drift fix that first. xemu n a real xbox do float math different too, the timesplitters repo has the whole horror story
4. new repo, `git submodule add` this one as `netplay`, check out a tag
5. wire it in with [INTEGRATING.md](INTEGRATING.md)
6. add a row up there

## about gauntlet dark legacy

lookin good on paper, its co-op all the way down. two things tho

- the [decomp i found](https://github.com/sabishii-bit/Gauntlet-Dark-Legacy-Decompilation) is the **gamecube** version. great for understandin the game, but it wont patch into an xbox xbe the way timesplitters does. needs an xbox decomp, or an xbox port made from that one
- its 4 players. the relay n the rooms do 4 already, lockstep n direct play do 2. that has to be built first, n it goes in here so every 4 player game gets it
