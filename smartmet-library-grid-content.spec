%define DIRNAME grid-content
%define LIBNAME smartmet-%{DIRNAME}
%define SPECNAME smartmet-library-%{DIRNAME}
Summary: grid file handling library
Name: %{SPECNAME}
Version: 26.12.25
Release: 1%{?dist}.fmi
License: MIT
Group: Development/Libraries
URL: https://github.com/fmidev/smartmet-library-grid-content
Source0: %{name}.tar.gz
BuildRoot: %{_tmppath}/%{name}-%{version}-%{release}-root-%(%{__id_u} -n)

# https://fedoraproject.org/wiki/Changes/Broken_RPATH_will_fail_rpmbuild
%global __brp_check_rpaths %{nil}

%if 0%{?rhel} && 0%{rhel} < 9
%define smartmet_boost boost169
%else
%define smartmet_boost boost
%endif

%define smartmet_fmt_min 12.0.0
%define smartmet_fmt_max 13.0.0
%define smartmet_fmt fmt-libs >= %{smartmet_fmt_min}, fmt-libs < %{smartmet_fmt_max}
%define smartmet_fmt_devel fmt-devel >= %{smartmet_fmt_min}, fmt-devel < %{smartmet_fmt_max}

BuildRequires: %{smartmet_boost}-devel
BuildRequires: gcc-c++
BuildRequires: %{smartmet_fmt_devel}
BuildRequires: gdal312-devel
BuildRequires: hiredis-devel
BuildRequires: libcurl-devel
BuildRequires: libicu-devel
BuildRequires: luajit-devel
BuildRequires: make
BuildRequires: omniORB-devel >= 4.3.0
BuildRequires: omniORBpy-devel >= 4.3.0
BuildRequires: rpm-build
BuildRequires: smartmet-library-gis-devel >= 26.12.3
BuildRequires: smartmet-library-grid-files-devel >= 26.12.21
BuildRequires: smartmet-library-macgyver-devel >= 26.12.3
BuildRequires: smartmet-library-spine-devel >= 26.12.3
BuildRequires: postgresql15-devel
Requires: hiredis
Requires: libcurl
Requires: luajit-devel
Requires: omniORB
Requires: gdal312
Requires: postgresql15-libs
Requires: smartmet-library-gis >= 26.12.3
Requires: smartmet-library-grid-files >= 26.12.21
Requires: smartmet-library-macgyver >= 26.12.3
Requires: smartmet-library-spine >= 26.12.3
#TestRequires: %{smartmet_boost}-devel
#TestRequires: %{smartmet_fmt_devel}
#TestRequires: gcc-c++
#TestRequires: make
#TestRequires: gdal312-devel
#TestRequires: luajit-devel
#TestRequires: omniORB-devel >= 4.3.0
#TestRequires: smartmet-library-gis-devel >= 26.12.3
#TestRequires: smartmet-library-grid-files-devel >= 26.12.21
#TestRequires: smartmet-library-macgyver-devel >= 26.12.3
#TestRequires: smartmet-library-newbase-devel >= 26.12.3
#TestRequires: smartmet-library-spine-devel >= 26.12.3
#TestRequires: smartmet-library-grid-files-test >= 26.10.16
#TestRequires: smartmet-test-data
#TestRequires: redis

Provides: %{SPECNAME}

%description
FMI Grid Content handling library

%prep
rm -rf $RPM_BUILD_ROOT

%setup -q -n %{SPECNAME}

# rpm -qi --filesbypkg lua-devel.x86_64 0:5.1.4-15.el7

%build
make %{_smp_mflags}

%install
%makeinstall

%clean
rm -rf $RPM_BUILD_ROOT

%post -p /sbin/ldconfig
%postun -p /sbin/ldconfig

%files
%defattr(0775,root,root,0775)
%{_libdir}/libsmartmet-%{DIRNAME}.so

%package -n %{SPECNAME}-devel
Summary: FMI Grid Content library development files
Provides: %{SPECNAME}-devel
Requires: %{SPECNAME}
Requires: smartmet-library-macgyver-devel >= 26.12.3
Requires: smartmet-library-gis-devel >= 26.12.3
Requires: smartmet-library-spine-devel >= 26.12.3
Requires: smartmet-library-grid-files-devel >= 26.12.21
Requires: omniORB-devel
Requires: hiredis-devel
Requires: libcurl-devel
Requires: %{smartmet_boost}-devel

%description -n %{SPECNAME}-devel
FMI Grid Content library development files

%files -n %{SPECNAME}-devel
%defattr(0664,root,root,0775)
%{_includedir}/smartmet/%{DIRNAME}

%changelog
* Fri Dec 25 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.25-1.fmi
- Limited the number of aggregation time steps of a parameter to 10000
- Time step loops stop when the request has been cancelled
- The grid.crs attribute accepts definitions only, not files or URLs

* Mon Dec 21 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.21-1.fmi
- Identify the values of local data server messages by their value cache key and stamp
- Report the conversion generation of the query server
- Move the value vector into the query result instead of copying it
- Requires grid-files 26.12.21

* Fri Dec 18 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.18-1.fmi
- Time series take each time from the newest run that has it, as queries of a single time do. A run that is newer but shorter than an older one was ignored: timestep=data used the run that extends furthest, and the time steps of a time list the run of the last time step and the run before it. A time series of the same analysis time still comes from the run that extends furthest

* Sat Dec 12 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.12-1.fmi
- Atomic shutdown flags and query server statistics counters
- Thread safe snapshot of the grid-files cache statistics
- Requires grid-files 26.12.12

* Fri Dec 11 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.11-1.fmi
- User information printout does not show the password

* Thu Dec 10 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.10-1.fmi
- Query results flag a data server error (Query::Flags::DataServerError) and a per-thread data error count is kept, so that callers do not cache responses lacking data because a grid file could not be read

* Wed Dec  9 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.12.9-1.fmi
- Add content geometry cache

* Tue Dec  8 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.12.8-1.fmi
- Repackage

* Fri Dec 04 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-5.fmi
- Strings are formatted with fmt::format into std::string instead of sprintf into character buffers of fixed size

* Fri Dec 4 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-4.fmi
- Describe the request in the printed errors of a parameter fetch

* Fri Dec 4 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-3.fmi
- Read the storage id of a file record from its own field
- Fix the removal of files from the cached file list of the content cache
- Keep the whole event data when an event is read from CSV
- Fix the paged record lists of the merging content server
- Mark the content of a storage deleted instead of deleting it
- Map the generation id of geometry events in the content merge
- Give a deletion time also to a broken grid file that had none
- Do not lose the content added during a full update of the data server
- Do not report success when a producer is added through the content merge
- Replace an updated file in the content cache also without the content swap
- Do not duplicate the records in a reload of the content cache without the content swap
- Do not add a file twice into the content cache without the content swap
- Follow the events of a restarted content source from the beginning in the content merge
- Remove the records marked as deleted from the lists of the content merge
- Rebuild the search structures when only a file record has changed
- Give every file its own data server local cache file name
- Copy a data server cache file again when the source file is newer
- Check the new file name when a Redis file record is renamed
- Do not use a closed Redis context in the database lock
- Treat Redis error replies of write commands as failures
- Remove the stray semicolon of the PostgreSQL geometry list queries
- Keep the PostgreSQL error message of a failed statement
- Insert the storage id of PostgreSQL file and content records
- Read the size, status and storage id of PostgreSQL file records
- Use the existing level and forecast number columns in PostgreSQL parameter queries
- Implement the time_t content searches of the PostgreSQL content server
- Remove only the record itself when a Redis content or geometry record changes
- Advance the PostgreSQL file id sequence after a file list insert
- Add the storageId columns to the shipped PostgreSQL table definitions
- Give PostgreSQL content records the producer and generation of their file
- Delete the content of a file deleted by a forecast time list in Redis and PostgreSQL
- Accept an empty forecast time list in the PostgreSQL content server
- Clear the geometries of the content cache on a CLEAR event
- Detect an unchanged content merge of several sources
- Do not report success from a content merge clear request
- Read the storage id of PostgreSQL producer, generation and content records
- Filter PostgreSQL content searches by the level type
- Limit the number of values of a data server rectangle request
- Write producer parameter lines in one format in all content server back ends
- Reload the content cache and merge after a gap in the event ids
- Reload the content cache on a STORAGE_CLEAR event of a merge
- Detect a content server restart in the data server also when the server has events
- Insert PostgreSQL files and their content in one transaction
- Delete only the matching content by generation and forecast time in all back ends
- Transfer the events and the start time of an empty content server over HTTP and CORBA
- Report the own start time of a content cache and merge, and change it when they reload
- Wait for missing event ids instead of reloading the content cache and merge at once
- Never lower the PostgreSQL file id sequence after a file list insert
- Copy a data server cache file again when its size or modification time differs
- Replace a data server cache file by renaming a new copy over it
- Build a new data server grid file when a file is added again or updated
- Clear the query server height and content caches of an old content source before they are used
- Take the ids of a PostgreSQL file list insert from the file id sequence
- Signal every Redis reconnect and apply no events fetched across a reconnect
- Show a Redis clear to the readers as a restart
- Apply the events of a content source in id order also in a data server without a content cache
- Give the newest visible Redis event as the last one while the next is being added

* Fri Dec 4 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-2.fmi
- Keep an empty last field of a configuration line without a newline

* Fri Dec 4 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-1.fmi
- Keep the content times and hash when a generation is constructed from CSV
- Write level records in the form they are read
- Keep the loaded Lua functions when a reload of the file fails
- Store own copies of the records of a batch in the memory content server
- Report the clearing of the memory content server to the caches
- Delete all content of the files deleted by forecast time
- Register the missing methods of the content server HTTP interface
- Fix the swapped HTTP handlers of the content lists by file id
- Fix the response key of addGeometryInfo in the HTTP interface
- Send the generation and producer ids in the geometry requests of the HTTP client
- Send the generation status with the name the HTTP server reads
- Fix the method name of deleteContentListByFileName in the HTTP client
- Read the content record of getContentInfo from its own response line
- Read the producer hash as an unsigned number in the HTTP client
- Send the geometry id in the parameter searches of the HTTP client
- Report a failed HTTP request as an error in the content server client
- Refresh the access time of the grid files that have no deletion time
- Keep the whole file name in the grid data when there is no data directory
- Hash every coordinate into the key of the height vector cache
- Keep the last field of a configuration line without a newline or with a comment
- Fix the null pointer dereference when a producer is renamed in the memory content server
- Advance the producer id counter when a producer is added with an explicit id
- Make getProducerInfoListByParameter of the memory content server work
- Sample the coordinates of large lists in the height vector cache key
- Refresh the level independent content cache entry with all levels
- Continue the search when a height level point query finds no height levels
- Set the source information of the value vectors of a height level
- Save the content files of the memory content server also when the record count stays the same
- Keep the content when the memory content server synchronizes with its content file
- Add the content of an interrupted synchronization to the parameter searches
- Send the level id in the event of a geometry added by the content file synchronization
- Send delete events only for existing records in the memory list deletes
- Assemble whole response lines in the HTTP content server client
- Do not lock the event list twice in EventInfoList::operator=
- Clear the result lists in the HTTP content server client getters
- Keep trailing UTF-8 letters of alias lines
- Write the latlon step of grid files as (last-first)/(size-1)
- Use half-open ranges in the grid version of REPLACE
- Look up a lazily loaded data server file in the data directory
- Implement the time_t content searches of the HTTP content server client
- Store the new values in the memory content server setContentInfo
- Reject content server HTTP request values containing line breaks
- Fail data requests for a registered local file that does not exist
- Handle INCLUDE_TIME_BEFORE/AFTER in all content searches as in the generation id search
- Select the newer run for an analysis time between runs also in time range queries
- Return missing for heights more than half a level outside the levels
- Rebuild the unit conversion aliases when their mapping file is reloaded
- Continue a fixed-step time range query in a concatenated producer on the query time steps
- Keep the producer and run of the first time step also for grid results

* Thu Dec 3 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.3-2.fmi
- Query function fixes: ROUND with negative decimals, IN_PRCNT and OUT_PRCNT and MODE with missing members, SUB and FEELS_LIKE with shorter grids, empty parentheses
- Fixed buffer overflows with long parameter names and point query time lists, list and generation copy holes, FileInfoList index checks, setCsv field splitting
- Fixed getParameterValueVectorByGeometryAndTime, height polygon values, level interpolated point values, producer concatenation cycles, empty forecast time ranges, UserManagement getUserInfo

* Thu Dec 3 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.3-1.fmi
- Repackaged due to the ABI change of the date library in macgyver

* Mon Nov 30 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.30-1.fmi
- GDAL error messages are now included in the exceptions thrown when a GDAL call fails

* Fri Nov 27 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.11.27-1.fmi
- Add cancelation check in possibly long operations

* Sat Nov 21 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.21-1.fmi
- A zero written as 0.0 is recognized as a numeric function argument, for example
  MUL{T-K;0.0} (committed after 26.11.20-1 was tagged)

* Fri Nov 20 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.20-1.fmi
- Functions and metric level parameters use the contour options of grid-files
  (closed ranges, extrapolation, strict, validate, desliver)
- Fixed numeric function arguments such as 0.0 being taken for parameter names, which made
  for example MUL{T;0.0} missing everywhere

* Wed Nov 18 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.18-1.fmi
- Query parameter names are no longer limited to 1000 characters

* Fri Nov 13 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.13-1.fmi
- Include cleanup: headers include what they use and prefer forward declarations,
  unnecessary includes removed. No functional changes, but code using these headers may
  need to add includes it used to get indirectly

* Wed Nov 11 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.11-1.fmi
- Fixed typos in messages, comments and identifiers

* Sat Nov 7 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.11.7-2.fmi
- Clamp maxRecords in HTTP content server requests
- Purge expired sessions periodically and cap the number of sessions

* Sat Nov 7 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.11.7-1.fmi
- Initialize member variables that some constructors left uninitialized
- Fixed storing the Newbase parameter id as a single character instead of a number string

* Thu Nov 5 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.11.5-1.fmi
- The height conversion file is read again until all its producers are known: when the query server
  started before the content cache knew the producers, metric level queries (e.g. T-K:MEPS:1093:3:m2)
  returned only missing values until a restart
- The data times of metric level queries are taken from any level of the level type, not from the
  level whose number equals the height (m100 had no times with timestep=data)
- Empty height content lists are not cached, and the height levels and contents are cached only for
  ready generations: a query made before the height producer's data had arrived (e.g. MEPSMTA HL-M
  for MEPS) left the heights of the generation missing

* Tue Oct 27 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.10.27-2.fmi
- Reverted the forecast time lists of the content servers (26.10.26-2) to the times of all the
  forecasts; the test is kept and fails until the new solution

* Tue Oct 27 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.10.27-1.fmi
- Reverted the forecast selection of queries without a forecast type (26.10.26-1) to try another
  solution; the tests of the selection are kept and fail until then

* Mon Oct 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.10.26-2.fmi
- The forecast time lists of the content servers (getContentTimeListBy..., the data times and the
  grid engine metadata) give for each parameter only the times of the forecast that a query
  without a forecast type selects, so an ensemble no longer lists times its control forecast
  does not have

* Mon Oct 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.10.26-1.fmi
- A query without a forecast type takes all its values from one forecast of the generation: the
  deterministic forecast, then the ensemble control forecast, then the smallest type and number.
  Previously each time step took the forecast sorted first, i.e. ensemble member 1 of MEPS

* Tue Oct 20 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.10.20-1.fmi
- Use UNIX socket with Valkey/Redis databse for tests

* Mon Oct 19 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.19-1.fmi
- Area queries (polygon, circle, path) no longer skip a producer whose producer file line continues it
  with another geometry (e.g. VIRE:1110;VIRE:1125): the other geometry is just not concatenated to
  the area. Previously all VIRE bbox and radius queries returned missing values
- Time range queries of areas concatenate only the producers of the same geometry

* Sat Oct 17 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.17-1.fmi
- Height queries interpolated in time used the contents and levels of the first time for both times;
  each time is now interpolated in height with its own contents and levels before the time
  interpolation (value vectors and point values)
- The per-thread parameter mapping, content and generation list caches are invalidated with atomic
  generation counters instead of unsynchronized one-second timestamps that could lose a reload
- getClosestLevelsByHeight checks the coordinate index of the height vectors
- addInterpolatedSpecialValue checks its own input
- Cache and Merge: removed dead branches in the content additions
- MemoryImplementation::sync*List: rescan the whole list when clearing the sync marks
- ContentInfoList: extract addContent and use isLiveContent everywhere (getContentInfoListByFileId
  34, getContentInfoListByForecastTime 34, getContentInfoListByGenerationId 30,
  getContentInfoListByProducerId 32, getContentListByForecastTime 34)
- QueryServer::ServiceImplementation: use getModificationOperation, setDefaultPrecision and the new
  reportDataServerError in all value functions
- QueryServer::ServiceImplementation: extract checkValueResult from the value functions
- QueryServer::ServiceImplementation: extract fetchContours and fetchByLocationType from the contour
  value functions
- ContentInfoList: lock and bound the unsorted paginated searches
- ContentInfoList: compare the next-time next-level candidate with itself
- Function_eq: compare two grids only once when the decimals are given
- QueryConfigurator: parse ISO 8601 timesteps and reject zero timesteps
- CacheImplementation: forward producer parameter searches by producer id
- Cache and Merge: check the stored content before using it
- MergeImplementation: look up stored contents by the merged file id
- DataServer: handle a grid file that addFile did not add
- QueryServer: stop the point height bisection when a level value fails
- QueryServer: remove the fixed size buffers from parameter parsing and special values
- QueryServer: detect GRIB2 files in getGridFiles
- QueryServer: keep the sub-metre part of the GRIB2 grid steps
- QueryServer: skip missing GRIB2 lambert conformal projection parameters
- QueryServer: check the data server result of interpolated value vectors
- QueryServer: report the data server service that failed in getValueVectors
- QueryServer: do not overflow the generation flags of the 32nd generation
- QueryServer: index the height levels from the original levels
- QueryServer: do not modify the cached parameter mapping vectors
- QueryServer: remove the unused forecast type and number of time step queries
- QueryServer::ServiceImplementation::getValueVectors: return the fetch and finish results directly
- Split functions with a cognitive complexity above 25 into smaller helpers, no functional changes
- ABI change: new or changed members in installed headers, dependent packages must be rebuilt

* Fri Oct 16 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.16-1.fmi
- PostgresqlImplementation::addContentList(list) renamed to addContentListToDatabase, it hid the
  virtual ServiceInterface::addContentList
- Fixed compiler warnings and clang-tidy findings (unused code, unreachable code, empty statements, member initialization, parameter passing, noexcept), no functional changes
- ABI change: parameters passed by const reference or by value, removed unused members and defaulted copy operations, dependent packages must be rebuilt

* Thu Oct 15 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.15-1.fmi
- Declare member functions and parameters const where nothing is modified (const correctness), no functional changes
- Requires 26.10.15 versions of spine, grid-files due to their ABI changes
- Fixed reading a missing group field from user definitions with only four fields
- Fixed mechanical clang-tidy findings (internal linkage, unused parameters, initialization, redundant code), no functional changes
- Fixed clang-tidy style findings (loops, nested conditionals, dead code)
- Fixed clang-tidy correctness findings (member initialization, rule of five, printf formats, dead stores)
- The duplicates of the windU, windV, windDir, streamU, streamV, streamDir, hypotenuse and feelsLike functions keep their type
- Failed worker threads end the process with _Exit instead of exit

* Sun Oct 11 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.11-1.fmi
- Failed file writes, closes and seeks are now reported instead of being ignored
- Use auto and return {} where clang-tidy suggests it, no functional changes
- Mark overriding methods override and use nullptr, no functional changes
- Use = default and using declarations where clang-tidy suggests it, no functional changes
- Remove redundant void parameter lists and use bool literals, no functional changes
- Use emplace and C++ standard library headers where clang-tidy suggests it, no functional changes
- Use raw string literals and std::make_shared where clang-tidy suggests it, no functional changes
- Use range-based for loops where clang-tidy suggests it, no functional changes

* Mon Oct 05 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.5-3.fmi
- VALID for point queries also skips the parameters whose grid does not cover the point, so
  a point outside the nowcast area gets the forecast value

* Mon Oct 05 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.5-2.fmi
- VALID for point queries now works like the grid version: the first parameter with data for
  the time is selected and its value is returned as such, a missing value is not filled from
  the later parameters

* Mon Oct 05 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.5-1.fmi
- Restored the grid version of VALID to return the first available grid as such. A missing value
  in the preferred grid (e.g. VIRENWC) means no precipitation and must not be filled from an
  older forecast (e.g. VIRE)

* Sat Oct 03 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.3-1.fmi
- Memory content server: loading a content directory no longer loses all generations (the
  grid engine "file" content source served no data), deletions no longer use freed records
  for their events, file updates are reported as FILE_UPDATED with the content count, and the
  content time range of a generation follows new content
- Content cache and merge server keep the new content of files registered again (rewritten
  files lost their messages until a restart)
- Query server: exact times are no longer rounded up to the next timestep in the single time
  methods, the requested time interpolation method is used (misspelled attribute), timestep=data
  returns values, RAD2DEG uses 180/pi and producers/generations are loaded before the first query
- Fixed SDEV_DIR, CHANGE, AND, OR, VALID and DIFF functions (units, missing values, grid versions)
- Fixed a stack buffer overflow in alias files with long continued lines and an uninitialized
  read in 13-field mapping lines
- Threads that were never started are no longer joined (undefined behaviour on destruction)
- Content cache and merge server: the search structures are reference counted and published
  under a lock, so a content update no longer deletes a structure that a long running request
  still uses, and readers never see a partially built structure (found with ThreadSanitizer).
  ABI change: CacheImplementation and MergeImplementation changed size, the grid engine and
  smartmet-tools-grid must be rebuilt
- ContentInfoList::getContentInfoByFileIdAndMessageIndex returns the found record
- Added unit and integration tests (memory server, content cache, content lists, functions,
  parsers, in-process query server); CI runs them

* Fri Oct 02 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.2-3.fmi
- Redis content storage skips file-ids still in use (and zero) when the 32-bit file-id counter
  wraps around. Long-lived files keep their old small ids, so a wrapped counter would otherwise
  give two files the same id. In production the counter was at 2.73e9 of 4.29e9 (wrap ~2028)
- Show the full 64-bit last event id in the admin state information instead of a truncated
  signed 32-bit value

* Fri Oct 02 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.2-2.fmi
- Content cache repairs a generation whose GENERATION_ADDED event failed to read it from the
  content storage: GENERATION_STATUS_CHANGED and GENERATION_UPDATED now add the missing generation
  instead of ignoring it. Previously one failed read hid the generation until a restart, and the
  backend kept serving the previous generation. Failed reads are now logged.

* Fri Oct 02 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.2-1.fmi
- Rebuilt against macgyver 26.10.2 where Fmi::Cache::Cache uses CLOCK eviction instead of LRU.
  CLOCK is faster than LRU since a cache hit only takes a shared lock (ABI change)

* Sat Sep 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.26-2.fmi
- Report the grid-files circle point cache in the cache statistics (Grid-files::circle_point_cache)

* Sat Sep 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.26-1.fmi
- Repackaged due to grid-files ABI changes
- Require the 26.9.26 releases of the SmartMet dependencies

* Thu Sep 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.24-2.fmi
- Security: PostgreSQL content server escapes every string inserted into SQL literals (SQL injection, e.g. getProducerInfoByName via grid-admin) and builds statements with fmt::format into std::string instead of sprintf into fixed stack buffers (stack overflow with long names)
- Security: Redis AUTH passes the password as an argument, not as the hiredis format string; reply strings are checked before use
- Security: session ids use 64 bits from std::random_device instead of mt19937_64 seeded with 32 bits

* Thu Sep 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.24-1.fmi
- Fixed origintime=latest time range queries (starttime/endtime=data) returning nothing when an older generation extends further
* Wed Sep 23 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.23-1.fmi
- Use std functions instead of boost
- Repackaged since moving from boost::shared_lock to std::shared_lock
* Wed Sep 16 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.16-1.fmi
- Repackaged due to Fmi::Cache::Cache locking changes
* Wed Sep  2 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.2-1.fmi
- Security improvements for Redis connections
* Sun Jul 12 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.7.12-1.fmi
- Free marked-deleted records in content swap mode and fix another memory leak
* Thu Jul  9 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.7.9-1.fmi
- Added warnings on geometries not configured properly into use
* Fri Jun 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.6.26-1.fmi
- Thread naming: Named the Content/Data/Query server maintenance and processing threads
* Wed Jun 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.24-2.fmi
- Pass the Trax grid smoother (contour.smooth.method/.radius/.passes/.boundary/.morphology/
  .preserve_missing) through to grid-files contouring
* Wed Jun 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.24-1.fmi
- Pass the contour.threads attribute through to grid-files contouring
* Mon Jun 15 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.15-1.fmi
- Repackaged due to ABI changes
- Re-enable fast native data fetching (the scan order is now normalized in grid-files)
- Skip the fast path for requests with a target cell resolution
* Tue May 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.5.26-1.fmi
- Disable fast native data downloading
* Fri Apr 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.4.24-1.fmi
- Improved content switching and logging about it
* Wed Apr 22 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.4.22-2.fmi
- Added possibility to subdivide contouring cells with bilinear interpolation
* Wed Apr 22 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.4.22-1.fmi
- Improving data fetching performace when using original geometries
- MergeImplementation: fix same-thread re-lock in init() and reloadData()
* Fri Apr 17 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.4.17-1.fmi
- Repackaged due to grid-files API changes
* Mon Apr 13 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.4.13-1.fmi
- Repackaged due to API changes
* Wed Mar 18 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.3.18-2.fmi
- Added support for multiple content sources
* Wed Feb  4 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.2.4-1.fmi
- Update to proj-9.7, gdal-3.12, fmt-12
* Mon Dec 29 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> 25.12.29-1.fmi
- Repackaged due to API changes
* Thu Nov 27 2025 Andris Pavēnis <andris.pavenis@fmi.fi> 25.11.27-1.fmi
- Update due to smartmet-library-grid-files changes and some other small changes
* Tue Nov  4 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.11.4-2.fmi
- Fixed stream direction functions
* Tue Nov  4 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.11.4-1.fmi
- Added new functions for calculating wind/stream direction from U/V components
* Wed Oct 15 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.10.15-1.fmi
- Repackaged due to grid-files API changes
* Mon Aug 25 2025 Andris Pavēnis <andris.pavenis@fmi.fi> 25.8.25-2.fmi
- Added support for Transverse Mercator projektion (grib2 only)
* Thu May 22 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.5.22-1.fmi
- Repackaged to hide dark() implementation details
* Tue Apr  8 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.4.8-1.fmi
- Improved parameter auto-mappings and added build-in parameter unit conversions
* Wed Mar 19 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.3.19-1.fmi
- Ported more functions from Lua to C++
- Added possibility to request state information
* Thu Feb 20 2025 Andris Pavēnis <andris.pavenis@fmi.fi> 25.2.20-1.fmi
- Update to gdal-3.10, geos-3.13 and proj-9.5
* Mon Feb 10 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.2.10-1.fmi
- Trim config file rows
* Thu Jan 30 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.1.30-1.fmi
- Fixed time and level interpolation used with lower resolution contours
* Thu Jan  9 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.1.9-1.fmi
- Added content info extensions for parameter details
- Fixed missing coordinate delivery for contour calculations
* Thu Nov 28 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.11.28-1.fmi
- Separate data and contour interpolation methods
* Thu Oct 31 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.31-1.fmi
- Minor fixes
* Mon Oct 28 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.28-1.fmi
- Added safety checks for shared pointers
* Sat Oct 26 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.26-1.fmi
- Disabling a possibility to concat area queries over different geometries
* Wed Oct 23 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.23-1.fmi
- Added a method for checking that the content server is ready for receiving requests
* Thu Oct 17 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.17-1.fmi
- Improved error messages
* Wed Oct 16 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.16-1.fmi
- Added a possiblity to cache grid files locally. Startup-cache was removed.
- Added and updated functions that are used in data requests
* Tue Sep  3 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.9.3-1.fmi
- New version due to smartmet-library-grid-files changes
* Wed Aug  7 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.8.7-1.fmi
- Update to gdal-3.8, geos-3.12, proj-94 and fmt-11
* Fri Jul 12 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.7.12-1.fmi
- Replace many boost library types with C++ standard library ones
* Fri Jun 14 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.6.14-1.fmi
- Repackaged with latest grid-files
* Mon Jun  3 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.6.3-1.fmi
- Repackaged due to grid-files ABI change
* Wed May 29 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.29-1.fmi
- Enabling multiple level definitions in a parameter name when using metric heights
* Wed May  8 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.8-1.fmi
- Fixed wrong initialization that disabled contour calculations.
* Mon May  6 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.5.6-1.fmi
- Use Date library (https://github.com/HowardHinnant/date) instead of boost date_time
* Fri May  3 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.3-1.fmi
- Added height based data queries
* Thu Apr  4 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.4.4-1.fmi
- Minor change to producer specs
* Thu Mar 14 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.3.14-1.fmi
- Reset cache creation time when the cache is reset to keep hit rate etc correct
* Fri Feb 23 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> 24.2.23-1.fmi
- Switch to luajit
* Tue Feb 20 2024 Mika Heiskanen <mheiskan@rhel8.dev.fmi.fi> - 24.2.20-1.fmi
- Enabled caching grids to disk
* Thu Feb  8 2024 Andris Pavenis <andris.pavenis@fmi.fi> 24.2.8-1.fmi
- Workaround build problem for RHEL7 (unresolved external references)
* Mon Feb  5 2024 Mika Heiskanen <mheiskan@rhel8.dev.fmi.fi> - 24.2.5-1.fmi
- Improved support for writing GRIB files
* Fri Dec 22 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.12.22-1.fmi
- Repackaged due to ThreadLock ABI changes
* Mon Nov 27 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.27-1.fmi
- Added new functions for data processing
* Mon Nov 20 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.20-1.fmi
- Fixed status checking when producers are concatenated
* Fri Nov 17 2023 Pertti Kinnia <pertti.kinnia@fmi.fi> - 23.11.17-1.fmi
- Reduced unnecessary copying of parameters and fixed emplace_back methods
* Fri Nov 10 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.10-1.fmi
- Improving removal of internal aggregation values
- Ignoring missing parameter values when finding min or max values
- Fixed queries where timestep,starttime or endtime is data
* Mon Oct 30 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.10.30-1.fmi
- Added simple local session management and user management
* Thu Oct 12 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.10.12-1.fmi
- Implemented aggregation functionality
* Fri Sep 29 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.9.29-1.fmi
- Added virtual grid features
- Added time aggregation for point requests
* Mon Sep 11 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.9.11-1.fmi
- Adding grid size coordinate cache statistics
* Fri Jul 28 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.7.28-1.fmi
- Repackage due to bulk ABI changes in macgyver/newbase/spine
* Mon Jul 10 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.7.10-1.fmi
- Use postgresql 15, gdal 3.5, geos 3.11 and proj-9.0
* Fri May 26 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.5.26-1.fmi
- Require omniORB-4.3.0 and add omniORBpy build require
* Mon Apr 17 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.4.17-1.fmi
- Added PostgreSQL support in order to replace Redis
* Thu Mar  9 2023 Mika Heiskanen <mheiskan@rhel8.dev.fmi.fi> - 23.3.9-1.fmi
- Fixed parsing of the forcast number range
- Fixed stack overflow issue in scanning alias files
* Mon Feb 20 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.2.20-1.fmi
- Added streamline processing
* Thu Jan 19 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.1.19-1.fmi
- Added grid reverse information indicators for data fetching operations
- Improved processing of functions in queries
- Avoiding possible dead-lock situation when old memory mapped files are cleaned
* Mon Dec 12 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.12.12-1.fmi
- Removed unused grid preloading functionality
* Tue Nov  8 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.11.8-1.fmi
- Bug fixes
- Info additions
- Enable re-mapping of external files
- Added more shutdown checkpoints
* Thu Oct 20 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.10.20-1.fmi
- Improved caching and data change detection
* Mon Oct 10 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.10.10-1.fmi
- Added server and protocol information
* Thu Sep 29 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.9.29-1.fmi
- Repackaged after Trax and GIS changes
* Wed Sep 21 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.9.21-1.fmi
- Disabling a conversion function call when parameter value is missing
* Fri Sep  9 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.9.9-1.fmi
- Added configuration for cache sizes and clear intervals
* Tue Aug 30 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.8.30-1.fmi
- Fix to cache counter initialization
* Wed Aug 24 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.8.24-1.fmi
- Fixed a problem with cache-size counters after cache clearing
* Tue Aug 23 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.8.23-1.fmi
- Improved cache statistics
* Fri Aug 19 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.8.19-1.fmi
- Added cache statistics
* Wed Aug 17 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.8.17-1.fmi
- Added support for EDR metadata queries
* Tue Jul 26 2022 Andris Pavenis <andris.pavenis@fmi.fi> 22.7.26-1.fmi
- Add missing joining threads
* Fri Jun 17 2022 Andris Pavēnis <andris.pavenis@fmi.fi> 22.6.17-1.fmi
- Add support for RHEL9. Update libpqxx to 7.7.0 (rhel8+) and fmt to 8.1.1
* Wed Jun  8 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.6.8-1.fmi
- Added tracking of generation modification times
* Wed Jun  1 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.6.1-1.fmi
- Improved ETag calculation support
* Tue May 24 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.5.24-1.fmi
- Repackaged due to NFmiArea ABI changes
* Mon Apr 25 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.4.25-1.fmi
- Improved shutdown logistics
* Wed Mar 30 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.30-1.fmi
- Use thread local caching for better speed
* Mon Mar 28 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.28-1.fmi
- Fixed queries that use values "latest", "oldest" or "newest" as an origintime
* Mon Mar 21 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.21-1.fmi
- Thread safety fix to contentc caching
* Thu Mar 17 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.17-1.fmi
- Prefer using make_shared
- Bug fix to content cache swapping
* Tue Mar 15 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.15-1.fmi
- Fixes to ModificationLock require recompile
* Thu Mar 10 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.10-1.fmi
- Fixed cache thread safety bug, improved cache speed
* Mon Mar  7 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.7-1.fmi
- Fixed potential deadlock
* Tue Mar  1 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.1-2.fmi
- Added cache cleaners
* Tue Mar  1 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.1-1.fmi
- Time cache thread safety fix
* Mon Feb 28 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.2.28-1.fmi
- Added geometry status information
* Mon Feb 14 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.2.14-1.fmi
- Fixed FeelsLike calculation
* Thu Feb 10 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.2.10-1.fmi
- Disabling area queries that try to concatenate different geometries
* Wed Feb  9 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.2.9-1.fmi
- Added geometry status information
* Tue Jan 25 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.1.25-1.fmi
- New service methods for generation handling
* Fri Jan 21 2022 Andris Pavēnis <andris.pavenis@fmi.fi> 22.1.21-1.fmi
- Repackage due to upgrade of packages from PGDG repo: gdal-3.4, geos-3.10, proj-8.2
* Thu Jan 13 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.1.13-1.fmi
- Improved climatological parameter handling
* Wed Jan  5 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.1.5-1.fmi
- Improved parameter mappings
* Tue Dec  7 2021 Andris Pavēnis <andris.pavenis@fmi.fi> 21.12.7-1.fmi
- Update to postgresql 13 and gdal 3.3
* Thu Nov 18 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.11.18-1.fmi
- Fixed content record removal
* Mon Nov 15 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.11.15-1.fmi
- Added modification time information
* Thu Nov 11 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.11.11-1.fmi
- Minor updates
* Fri Oct 29 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.10.29-1.fmi
- New service methods
* Tue Oct 19 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.10.19-1.fmi
- Added low level filtering capability
* Mon Oct 11 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.10.11-1.fmi
- Simplified grid storage structures
* Mon Oct  4 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.10.4-1.fmi
- Minor improvements
* Wed Sep 15 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.9.15-1.fmi
- NetCDF support
* Tue Aug 31 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.8.31-1.fmi
- Repackaged due to Spine changes
* Wed Aug 18 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.8.18-1.fmi
- Improved data search when the origintime is given
* Mon Aug  2 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.8.2-1.fmi
- Use atomic_shared_ptr instead of atomic_store/load
* Tue Jul 27 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.7.27-1.fmi
- Fixed some integer to string assignments to use std::to_string
* Tue Jun  8 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.6.8-1.fmi
- Reduced memory use of data archive browsers
* Tue Jun  1 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.6.1-1.fmi
- Reduced memory usage
* Tue May 25 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.5.25-1.fmi
- Repackaged due to grid-files ABI changes
* Mon Mar 29 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.3.29-1.fmi
- Updated content sorting/searching orders
* Mon Mar 15 2021 Andris Pavēnis <andris.pavenis@fmi.fi> - 21.3.15-1.fmi
- Add missing dependencies for devel package
* Thu Mar  4 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.3.4-1.fmi
- Checking that the grid messages are not added multiple times
- Initializing messages before the grid file is added into the GridFileManager
* Wed Mar  3 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.3.3-1.fmi
- Added possibilify to disable grid-services
* Wed Feb  3 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.2.3-1.fmi
- Prefer time_t over std::string for speed
* Wed Jan 27 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.27-1.fmi
- Performance improvements
* Tue Jan 19 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.19-1.fmi
- Performance improvements
* Mon Jan 18 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.18-1.fmi
- Performance improvements
* Thu Jan 14 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.14-1.fmi
- Repackaged smartmet to resolve debuginfo issues
* Mon Jan 11 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.11-1.fmi
- Repackaged due to grid-files API changes
* Mon Jan  4 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.4-1.fmi
- Fixed deprecated copy constructors
* Mon Dec 28 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.12.28-1.fmi
- Updated GDAL dependencies
- Updated postgresql dependencies
* Thu Dec  3 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.12.3-1.fmi
- Enabled use of a secondary redis server
- Improved level handling
* Mon Nov 30 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.11.30-1.fmi
- Improved updating of configuration structures
* Tue Nov 24 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.11.24-2.fmi
- Fixed conversion of modification times
* Tue Nov 24 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.11.24-1.fmi
- Performance improvements
- New C+ query functions
- Improved redis locking mechanism
- Fixed alias usage as a part of parameter identifier
- Improved content deletion time handling
- Added numeric forecastTime into the ContentInfo class
* Thu Oct 22 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.10.22-1.fmi
- Performance improvements
* Thu Oct 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.10.15-1.fmi
- Added new C++ query functions
- Improved Redis locking mechanism 
- Minor bug fixes
- Refactored code
- Use boost atomic operations
- Removing grid files whose predefined message positions exceed the file size
* Tue Oct  6 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.10.6-1.fmi
- Deadlock fix
* Thu Oct  1 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.10.1-1.fmi
- Removing grid files which predefined message positions exceeds the file size
- Use atomic shared pointers to speed up search structures
* Thu Sep 24 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.24-1.fmi
- Rebuilt due to debuginfo issues
* Wed Sep 23 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.23-1.fmi
- Avoid locking by using copied data structures for R/O operations
- Use Fmi::Exception instead of Spine::Exception
* Mon Sep 21 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.21-1.fmi
- Fixed WriteLock to ReadLock in getFileById
* Fri Sep 18 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.18-1.fmi
- Performance improvements
* Tue Sep 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.15-2.fmi
- Fixed time interpolation not to extrapolate
* Tue Sep 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.15-1.fmi
- Performance improvements
* Mon Sep 14 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.14-1.fmi
- GRID file support ABI changed
* Mon Sep  7 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.7-1.fmi
- Updated grid coordinate processing and caching
* Thu Sep  3 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.3-1.fmi
- Fixed cache size initialization which caused a crash if redis is empty
* Mon Aug 31 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.31-1.fmi
- New service methods and performance optimizations
- Added automatic content synchronization from CSV files
* Fri Aug 21 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.21-2.fmi
- Use Fmi::to_string instead of std::to_string for speed
* Fri Aug 21 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.21-1.fmi
- Upgrade to fmt 6.2
* Wed Aug 19 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.19-1.fmi
- Use case sensitive time comparisons for better speed
* Tue Aug 18 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.18-1.fmi
- More speed improvements
* Fri Aug 14 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.14-1.fmi
- Further speed improvements
* Tue Aug 11 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.11-1.fmi
- Speed improvements
* Mon Jun 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.6.15-1.fmi
- Small improvements to file locking
* Mon Jun  8 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.6.8-1.fmi
- Improved virtual file functionality
- Improved forecast number handling
* Tue May 19 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.5.19-1.fmi
- Allow redis locks from different users
* Mon May 18 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.5.18-1.fmi
- Fixed a bug in redis locking
* Fri May 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.5.15-1.fmi
- Added checks for existence of memory mapped files
* Thu Apr 30 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.4.30-1.fmi
- Improved search with grib-id
- Integrated corba-server
* Sat Apr 18 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.4.18-1.fmi
- Upgrade to Boost 1.69
* Fri Apr  3 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.4.3-1.fmi
- Request forwarding is now configurable
- Added producer alias handling
- Minor fixes
* Wed Mar 18 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.3.18-1.fmi
- Fixed temporary memory allocation from stack to heap
* Tue Mar 10 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.3.10-1.fmi
- Memory locking is now configurable, since EC locking may take too much memory on small servers
* Thu Mar  5 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.3.5-1.fmi
- Added dem and land cover information access into the QueryServer
* Tue Feb 25 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.2.25-1.fmi
- Improved producer information gathering
* Wed Feb 19 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.2.19-1.fmi
- Enabled native message fetching
- Performance improvements
- Disabling geometry chanegs when producer is not defined
* Wed Jan 29 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.1.29-1.fmi
- Fixed memory leaks
- Removed unnecessary attributes
- Make sure configuration updates are noticed
* Tue Jan 21 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.1.21-1.fmi
- Added thread protection for the content cache
- Significant performance improvements
- Added message position and size to the CSV header
* Thu Jan 16 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.1.16-1.fmi
- Performance improvements
- Fixed event synchronization
* Fri Dec 13 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.12.13-1.fmi
- Fixed content synchronization
* Wed Dec 11 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.12.11-1.fmi
- Added size checks on redis operations
* Wed Dec  4 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.12.4-1.fmi
- Added new return attributes
- Fixed crop area coordinates
* Fri Nov 22 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.11.22-1.fmi
- Fixed grid conversion bug
* Wed Nov 20 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.11.20-1.fmi
- Repackaged due to newbase and spine ABI changes
* Wed Nov 13 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.11.13-1.fmi
- Fixed polygon based search when a LUA function is used
* Thu Nov  7 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.11.7-1.fmi
- Added alternative query methods
* Fri Oct 25 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.10.25-1.fmi
- New service methods
- Performance improvements
- Minor fixes
* Tue Oct  1 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.10.1-1.fmi
- Repackaged due to ABI changes in SmartMet libraries
* Fri Sep 20 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.9.20-1.fmi
- Added -fno-omit-frame-pointer for better profiling
* Thu Sep 19 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.9.19-1.fmi
- New information flags
- Improvements to virtual file management
- Fixed time interpolation of vector data
* Fri Aug  9 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.8.9-1.fmi
- Numerous improvements
* Tue May 14 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.5.15-1.fmi
- Updated grid-files dependency
* Fri May 10 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.5.10-1.fmi
- Use original parameter values in new grib files
* Mon May  6 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.5.6-1.fmi
- Support for downloading GRIB files
* Tue Apr  2 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.4.2-1.fmi
- Bug fix to origintime handling
- Default forecastType is now 'undefined'
* Tue Mar 19 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.3.19-1.fmi
- Recompiled due to grid-files header changes
* Fri Mar 15 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.3.15-1.fmi
- Various improvements
* Fri Feb 15 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.2.15-1.fmi
- Various improvements
* Thu Jan 17 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.1.17-1.fmi
- Various improvements
* Tue Oct 23 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.10.23-1.fmi
- New service methods
* Mon Oct 15 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.10.15-1.fmi
- Added a possibility to query information by forecast number range
- Fixed the alias list cleaning before reloading
* Mon Oct  1 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.10.1-1.fmi
- New release
* Wed Sep 26 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.9.26-1.fmi
- Version update
* Mon Sep 10 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.9.10-2.fmi
- Bug fix to forecast time handling
* Mon Sep 10 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.9.10-1.fmi
- Version update
* Mon Sep  3 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.9.3-1.fmi
- Bug fix release
* Thu Aug 30 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.8.30-1.fmi
- Silenced CodeChecker warnings
* Tue Aug 28 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.8.28-1.fmi
- Package latest version
* Mon Aug 27 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.8.27-1.fmi
- Package latest version
* Thu Jun 14 2018 Roope Tervo <roope.tervo@fmi.fi> - 18.6.14-1.fmi
- Build for testing
* Thu Feb  8 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.2.8-1.fmi
- First packaged version
