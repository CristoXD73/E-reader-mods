import SwiftUI

/// Your reading, and everything about the reader itself.
struct MeView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var store = ReadingStore.shared
    @ObservedObject private var backup = Backup.shared
    @ObservedObject private var reader = ReaderWatch.shared
    @State private var allWords = false
    @State private var chosen: Set<String> = MeView.first
    @State private var sure = false

    /// For the pictures that are taken while building.
    private static var first: Set<String> {
        #if DEBUG
        if let word = UserDefaults.standard.string(forKey: "word") { return [word] }
        #endif
        return []
    }

    var body: some View {
        if let page = model.page {
            ZStack(alignment: .topLeading) {
                switch page {
                case .find: NativeFindView(find: model.deviceFind)
                case .link: SettingsView().padding(.top, 48)
                case .files: ReaderFilesView().padding(.top, 48)
                }
                Button { model.page = nil } label: {
                    Image(systemName: "chevron.left").font(.system(size: 17, weight: .medium)).foregroundStyle(Look.bone)
                        .frame(width: 44, height: 44).background(Look.raised, in: Circle())
                }
                .buttonStyle(.plain).padding(.leading, 16).padding(.top, 2).accessibilityLabel("Back")
            }
            .background(Look.ink.ignoresSafeArea())
        } else { home }
    }

    private var home: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 26) {
                HStack(alignment: .firstTextBaseline) {
                    Text(model.readerName).font(Look.font(30, .light)).lineLimit(1)
                    Spacer()
                    if let battery = reader.battery { Text("\(battery)% battery").font(Look.font(16)).foregroundStyle(Look.quiet) }
                }
                reading
                VStack(spacing: 0) {
                    row("Files on the reader", "Look, delete, save to this phone", "folder") { model.page = .files }
                    row("Find it", "Where it was last, and flash its light", "location") { model.page = .find }
                    row("Pairing and name", ReaderHub.shared.paired ? "Paired" : "Not paired yet", "link") { model.page = .link }
                }
                safety
                if !store.log.reading.books.isEmpty { books }
                if !store.log.words.isEmpty { words }
                if !store.log.highlights.isEmpty { marks }
            }
            .padding(.horizontal, 20).padding(.top, 12).padding(.bottom, 110)
        }
        .scrollIndicators(.hidden)
        .defaultScrollAnchor(Self.first.isEmpty ? .top : .bottom)
        .overlay(alignment: .bottom) { deleteBar }
        .foregroundStyle(Look.bone)
        .onAppear { if Date().timeIntervalSince1970 - store.log.at > 1800 { store.refresh(quietly: true) } }
    }

    // MARK: Reading

    private var days: [String: Int] { store.log.reading.days }

    private var reading: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(alignment: .top, spacing: 0) {
                number(Self.time(days.values.reduce(0, +)), "read in all")
                number(Self.time(days[DayName.format(Date())] ?? 0), "today")
                number("\(streak)", streak == 1 ? "day in a row" : "days in a row")
            }
            HeatMap(days: days)
            HStack {
                Text(store.why.isEmpty ? when : store.why).font(Look.font(14)).opacity(0.75)
                Spacer(minLength: 8)
                Button { store.refresh() } label: {
                    Group { if store.busy { ProgressView().tint(Look.ink) } else { Text("Update").font(Look.font(16, .medium)) } }
                        .padding(.horizontal, 16).frame(minHeight: 40).foregroundStyle(Look.iris).background(Look.ink, in: Capsule())
                }
                .buttonStyle(.plain).disabled(store.busy)
            }
        }
        .padding(18)
        .foregroundStyle(Look.ink)
        .background(Look.iris, in: RoundedRectangle(cornerRadius: 24))
    }

    private var when: String {
        store.log.at == 0 ? "Update it while the reader is awake." : "As of \(Date(timeIntervalSince1970: store.log.at).formatted(.relative(presentation: .named)))"
    }

    private func number(_ big: String, _ small: String) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Text(big).font(Look.font(30, .medium)).lineLimit(1).minimumScaleFactor(0.6)
            Text(small).font(Look.font(14)).opacity(0.75)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .accessibilityElement(children: .combine)
    }

    private var streak: Int {
        var day = Date(), count = 0
        if days[DayName.format(day)] == nil { day = Self.before(day) }  // today is not over
        while days[DayName.format(day)] != nil { count += 1; day = Self.before(day) }
        return count
    }

    private static func before(_ day: Date) -> Date { Calendar.current.date(byAdding: .day, value: -1, to: day) ?? day.addingTimeInterval(-86400) }

    static func time(_ secs: Int) -> String { secs >= 36000 ? "\(secs / 3600) h" : secs >= 3600 ? "\(secs / 3600) h \(secs % 3600 / 60)" : "\(secs / 60) min" }

    private var books: some View {
        section("Books") {
            ForEach(store.log.reading.books.prefix(12), id: \.self) { book in
                VStack(alignment: .leading, spacing: 6) {
                    HStack(alignment: .firstTextBaseline) {
                        Text(book.title).font(Look.font(18)).lineLimit(1)
                        Spacer()
                        Text(Self.time(book.secs)).font(Look.font(15)).foregroundStyle(Look.quiet)
                    }
                    ProgressView(value: Double(min(100, max(0, book.to))), total: 100).tint(Look.iris).accessibilityLabel("\(book.to) percent read")
                }
                .padding(.vertical, 9)
            }
        }
    }

    private var words: some View {
        section("Words you looked up") {
            Text("Press the ones you want to delete.").font(Look.font(15)).foregroundStyle(Look.quiet)
            LazyVStack(spacing: 0) {
                ForEach(store.log.words.prefix(allWords ? 500 : 5), id: \.self) { word in
                    let on = chosen.contains(word.word)
                    Button { if on { chosen.remove(word.word) } else { chosen.insert(word.word) } } label: {
                        HStack(alignment: .top, spacing: 14) {
                            VStack(alignment: .leading, spacing: 2) {
                                Text(word.word).font(Look.font(19, .medium)).foregroundStyle(Look.marigold)
                                Text(word.means).font(Look.font(16)).lineLimit(3)
                                if !word.book.isEmpty { Text(word.book).font(Look.font(14)).foregroundStyle(Look.quiet).lineLimit(1) }
                            }
                            .multilineTextAlignment(.leading)
                            Spacer(minLength: 0)
                            Image(systemName: on ? "checkmark.circle.fill" : "circle").font(.system(size: 22)).foregroundStyle(on ? Look.coral : Look.quiet.opacity(0.5)).padding(.top, 2)
                        }
                        .padding(.vertical, 10).padding(.horizontal, 12)
                        .background(on ? Look.raised : .clear, in: RoundedRectangle(cornerRadius: 14))
                        .contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .accessibilityAddTraits(on ? .isSelected : [])
                }
            }
            .padding(.horizontal, -12)
            if store.log.words.count > 5, !allWords { Pill("All \(store.log.words.count) words") { allWords = true }.padding(.top, 6) }
        }
    }

    /// Stays in sight however long the list is.
    @ViewBuilder
    private var deleteBar: some View {
        if !chosen.isEmpty {
            HStack(spacing: 10) {
                Pill("Delete \(chosen.count) \(chosen.count == 1 ? "word" : "words")", tint: Look.coral, wide: true) { sure = true }
                Pill("Cancel", wide: true) { chosen = [] }.frame(width: 120)
            }
            .padding(10)
            .background(Look.ink, in: Capsule())
            .overlay(Capsule().strokeBorder(Look.bone.opacity(0.15)))
            .padding(.horizontal, 14).padding(.bottom, 96)
            .confirmationDialog("Delete \(chosen.count == 1 ? "“\(chosen.first ?? "")”" : "\(chosen.count) words") from the phone and the reader?", isPresented: $sure, titleVisibility: .visible) {
                Button("Delete", role: .destructive) {
                    let words = chosen
                    chosen = []
                    store.forget(words) { model.toast = $0 }
                }
                Button("Cancel", role: .cancel) {}
            } message: { Text("This cannot be undone.") }
        }
    }

    private var marks: some View {
        section("Highlights") {
            ForEach(store.log.highlights.prefix(30), id: \.self) { mark in
                VStack(alignment: .leading, spacing: 5) {
                    Text(mark.text).font(.system(size: 18, design: .serif)).textSelection(.enabled)
                    Text(mark.book).font(Look.font(14)).foregroundStyle(Look.quiet).lineLimit(1)
                }
                .padding(.leading, 14)
                .overlay(alignment: .leading) { Rectangle().fill(Look.coral).frame(width: 3) }
                .padding(.vertical, 9)
            }
        }
    }

    // MARK: The reader

    private var safety: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline) {
                Text("Backup to this phone").font(Look.font(20, .medium))
                Spacer()
                if !backup.busy, let at = backup.doneAt { Text(Date(timeIntervalSince1970: at).formatted(.relative(presentation: .named))).font(Look.font(15)).foregroundStyle(Look.quiet) }
            }
            Text(backup.line.isEmpty ? "Copies the books, manga and settings on the reader into the Files app. The Wi-Fi password and keys are left out." : backup.line)
                .font(Look.font(16)).foregroundStyle(Look.quiet)
            if backup.busy { ProgressView(value: min(1, backup.part)).tint(Look.leaf) }
            Pill(backup.busy ? "Stop" : "Back up now", tint: backup.busy ? nil : Look.leaf) { backup.busy ? backup.stop() : backup.start() }
        }
        .padding(18)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(Look.raised, in: RoundedRectangle(cornerRadius: 24))
    }

    private func section<Inside: View>(_ title: String, @ViewBuilder _ inside: () -> Inside) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(Look.font(21, .medium)).padding(.bottom, 4)
            inside()
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }

    private func row(_ title: String, _ about: String, _ icon: String, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            HStack(spacing: 16) {
                Image(systemName: icon).font(.system(size: 19)).foregroundStyle(Look.iris).frame(width: 26)
                VStack(alignment: .leading, spacing: 1) {
                    Text(title).font(Look.font(19))
                    Text(about).font(Look.font(15)).foregroundStyle(Look.quiet)
                }
                Spacer()
                Image(systemName: "chevron.right").font(.system(size: 13, weight: .medium)).foregroundStyle(Look.quiet)
            }
            .padding(.vertical, 11)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
    }
}

/// Twenty weeks, one square a day. The darker, the longer you read.
private struct HeatMap: View {
    var days: [String: Int]

    var body: some View {
        let calendar = Calendar.current, today = Date()
        let past = (calendar.component(.weekday, from: today) - calendar.firstWeekday + 7) % 7
        HStack(spacing: 3) {
            ForEach(0..<20, id: \.self) { week in
                VStack(spacing: 3) {
                    ForEach(0..<7, id: \.self) { day in
                        let back = (19 - week) * 7 + past - day
                        let secs = back < 0 ? 0 : days[DayName.format(calendar.date(byAdding: .day, value: -back, to: today) ?? today)] ?? 0
                        RoundedRectangle(cornerRadius: 3)
                            .fill(Look.ink.opacity(back < 0 ? 0 : secs == 0 ? 0.1 : secs < 600 ? 0.32 : secs < 1800 ? 0.56 : secs < 3600 ? 0.8 : 1))
                            .aspectRatio(1, contentMode: .fit)
                    }
                }
            }
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("Reading time of the last twenty weeks")
    }
}

// MARK: - Files

struct ReaderFilesView: View {
    private struct Row: Identifiable { var id: String { path }; var name: String; var path: String; var folder: Bool; var size: Int }

    @EnvironmentObject var model: AppModel
    @State private var place = "Books"
    @State private var path = "/Books"
    @State private var rows: [Row] = []
    @State private var busy = false
    @State private var why = ""
    @State private var turn = 0
    @State private var doomed: Row?

    private static let places = ["Books": "/Books", "Manga": "/Manga", "Wallpapers": "/wallpapers", "Fonts": "/fonts", "Everything": "/"]
    private static let order = ["Books", "Manga", "Wallpapers", "Fonts", "Everything"]

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 12) {
                Chips(names: Self.order, chosen: place, tint: Look.iris) { place = $0; open(Self.places[$0] ?? "/") }
                if path != Self.places[place] {
                    Button { open((path as NSString).deletingLastPathComponent) } label: {
                        Label((path as NSString).lastPathComponent, systemImage: "chevron.left").font(Look.font(18)).lineLimit(1).frame(minHeight: 44).contentShape(Rectangle())
                    }
                    .buttonStyle(.plain).padding(.horizontal, 20)
                }
                if busy { ProgressView().tint(Look.iris).frame(maxWidth: .infinity, minHeight: 100) } else if !why.isEmpty {
                    VStack(alignment: .leading, spacing: 10) {
                        Text(why).font(Look.font(17)).foregroundStyle(Look.quiet)
                        Pill("Try again") { open(path) }
                    }
                    .padding(.horizontal, 20)
                } else if rows.isEmpty { Text("Nothing here yet.").font(Look.font(17)).foregroundStyle(Look.quiet).padding(.horizontal, 20) }
                LazyVStack(spacing: 0) {
                    ForEach(rows) { row in
                        line(row)
                        Rectangle().fill(Look.bone.opacity(0.1)).frame(height: 1)
                    }
                }
                .padding(.horizontal, 20)
                .opacity(busy ? 0 : 1)
            }
            .padding(.top, 10).padding(.bottom, 110)
        }
        .scrollIndicators(.hidden)
        .foregroundStyle(Look.bone)
        .onAppear { open(path) }
        .confirmationDialog(doomed.map { "Delete “\($0.name)”\($0.folder ? " and everything in it" : "") from the reader?" } ?? "", isPresented: Binding(get: { doomed != nil }, set: { if !$0 { doomed = nil } }), titleVisibility: .visible) {
            Button("Delete", role: .destructive) { if let doomed { delete(doomed) } }
            Button("Cancel", role: .cancel) {}
        } message: { Text("This cannot be undone.") }
    }

    private func line(_ row: Row) -> some View {
        HStack(spacing: 12) {
            Button { if row.folder { open(row.path) } } label: {
                HStack(spacing: 12) {
                    if row.folder { Image(systemName: "folder").foregroundStyle(Look.iris) }
                    VStack(alignment: .leading, spacing: 1) {
                        Text(row.folder ? row.name : (row.name as NSString).deletingPathExtension).font(Look.font(18)).lineLimit(2).multilineTextAlignment(.leading)
                        if !row.folder { Text(ByteCountFormatter.string(fromByteCount: Int64(row.size), countStyle: .file)).font(Look.font(14)).foregroundStyle(Look.quiet) }
                    }
                    Spacer(minLength: 0)
                }
                .frame(minHeight: 56).contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            Menu {
                if !row.folder { Button("Save to this phone", systemImage: "square.and.arrow.down") { save(row) } }
                if row.name.lowercased().hasSuffix(".bmp") { Button("Use as sleep screen", systemImage: "moon") { sleep(row) } }
                Button("Delete", systemImage: "trash", role: .destructive) { doomed = row }
            } label: { Image(systemName: "ellipsis").foregroundStyle(Look.quiet).frame(width: 40, height: 44).contentShape(Rectangle()) }
                .buttonStyle(.plain).accessibilityLabel("More for \(row.name)")
        }
    }

    private func open(_ to: String) {
        turn += 1
        let mine = turn
        path = to; busy = true; why = ""; rows = []
        DispatchQueue.global(qos: .userInitiated).async {
            let found = Result {
                try ReaderHub.shared.run(.full) { link -> [Row] in
                    let all = try link.list(to).compactMap { one -> Row? in
                        guard let name = one["name"] as? String, !name.hasPrefix(".") else { return nil }  // hidden ones belong to the reader
                        let folder = one["dir"] as? Bool == true || (one["dir"] as? NSNumber)?.intValue == 1
                        return Row(name: name, path: (to == "/" ? "" : to) + "/" + name, folder: folder, size: (one["size"] as? NSNumber)?.intValue ?? 0)
                    }
                    return all.sorted { $0.folder != $1.folder ? $0.folder : $0.name.localizedStandardCompare($1.name) == .orderedAscending }
                }
            }
            DispatchQueue.main.async {
                guard mine == turn else { return }
                busy = false
                switch found {
                case .success(let all): rows = all
                case .failure(let error): why = error.localizedDescription
                }
            }
        }
    }

    private func work(_ starting: String, _ done: String, after: @escaping () -> Void = {}, _ job: @escaping (X4Link) throws -> Void) {
        model.toast = starting
        DispatchQueue.global(qos: .userInitiated).async {
            var words = done
            do { try ReaderHub.shared.run(.quick, job) } catch { words = error.localizedDescription }
            DispatchQueue.main.async { model.toast = words; if words == done { after() } }
        }
    }

    private func delete(_ row: Row) {
        let extra: [String: Any] = row.folder ? ["path": row.path, "all": true] : ["path": row.path]
        work("Deleting", "Deleted", after: { rows.removeAll { $0.path == row.path } }) { _ = try $0.ask("remove", extra: extra) }
    }

    private func sleep(_ row: Row) {
        work("Setting it", "It shows the next time the reader sleeps") { link in
            let data = try link.get(row.path)
            try link.put(data, path: "/sleep.bmp")
            _ = try link.ask("set", extra: ["values": ["sleepScreen": 2]])
        }
    }

    private func save(_ row: Row) {
        model.toast = "Fetching \(row.name)"
        DispatchQueue.global(qos: .userInitiated).async {
            let got = Result { try ReaderHub.shared.run(.quick) { try $0.get(row.path) } }
            DispatchQueue.main.async {
                switch got {
                case .success(let data): model.toast = ""; Share.show(data, name: row.name)
                case .failure(let error): model.toast = error.localizedDescription
                }
            }
        }
    }
}
