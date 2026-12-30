import SwiftUI

/// Everything there is to get: books, museum pictures, manga, typefaces and small apps for the reader.
struct BrowseView: View {
    @EnvironmentObject var model: AppModel
    @AppStorage("browse") private var place = "Books"

    private static let places = ["Books", "Wallpapers", "Manga", "Fonts", "Apps"]

    @AppStorage("appsView") private var appsView = "reels"

    var body: some View {
        if place == "Apps", appsView == "reels" {
            ZStack(alignment: .top) {
                AppReels { appsView = "grid" }
                chips.padding(.vertical, 10)
            }
            .foregroundStyle(Look.bone)
        } else {
            VStack(spacing: 0) {
                chips.padding(.vertical, 10)
                switch place {
                case "Wallpapers": MuseumView()
                case "Manga": WebPane(url: model.page("manga.html")).ignoresSafeArea(edges: .bottom)
                case "Fonts": FontsView()
                case "Apps": AppsView { appsView = "reels" }
                default: StoreView()
                }
            }
            .foregroundStyle(Look.bone)
        }
    }

    private var chips: some View { Chips(names: Self.places, chosen: place, tint: Look.sky) { place = $0 } }
}

// MARK: - Books

/// A picture from the web that stays, once it was there.
struct NetPicture<Holder: View>: View {
    var address: String
    var side: Int
    var fill = false
    @ViewBuilder var holder: () -> Holder
    @State private var image: CGImage?

    var body: some View {
        Group {
            if let image = image ?? PictureStore.shared.now(address, side: side) {
                Image(decorative: image, scale: 1).resizable().aspectRatio(contentMode: fill ? .fill : .fit)
            } else { holder() }
        }
        .task(id: address) { image = await PictureStore.shared.picture(address, side: side) }
    }
}

struct StoreView: View {
    struct Library: Codable, Hashable { var name: String; var url: String }

    @EnvironmentObject var model: AppModel
    @AppStorage("libraries") private var kept = Data()
    @State private var subject = "Popular"
    @State private var library: Library?
    @State private var shelf = Catalog.Shelf()
    @State private var trail: [Catalog.Shelf] = []
    @State private var what = ""
    @State private var busy = false
    /// The next page is on its way: what is there stays as it is.
    @State private var adds = false
    @State private var why = ""
    @State private var turn = 0
    @State private var shown: StoreBook?
    @State private var adding = false
    @State private var address = ""

    private var libraries: [Library] { (try? JSONDecoder().decode([Library].self, from: kept)) ?? [] }
    private let columns = Array(repeating: GridItem(.flexible(), spacing: 14, alignment: .top), count: 3)

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                HStack(spacing: 10) {
                    SearchField(prompt: library == nil ? "Title or author" : "Search \(library?.name ?? "")", text: $what) { search() }
                    Menu {
                        Button("Project Gutenberg") { enter(nil) }
                        ForEach(libraries, id: \.self) { one in Button(one.name) { enter(one) } }
                        Divider()
                        Button("Add your own library") { address = ""; adding = true }
                        if let library { Button("Remove \(library.name)", role: .destructive) { save(libraries.filter { $0 != library }); enter(nil) } }
                    } label: {
                        Image(systemName: "books.vertical").font(.system(size: 18)).frame(width: 48, height: 48).background(Look.raised, in: RoundedRectangle(cornerRadius: 16))
                    }
                    .buttonStyle(.plain).accessibilityLabel("Libraries")
                }
                .padding(.horizontal, 20)

                if library == nil {
                    Chips(names: Catalog.subjects.map(\.name), chosen: subject, tint: Look.sky) { name in
                        subject = name; what = ""; trail = []
                        if let url = Catalog.subjects.first(where: { $0.name == name })?.url { load { try Catalog.look(url) } }
                    }
                }

                if !trail.isEmpty {
                    Button { if let last = trail.popLast() { turn += 1; busy = false; why = ""; shelf = last } } label: {
                        Label(shelf.title.isEmpty ? "Back" : shelf.title, systemImage: "chevron.left").font(Look.font(18)).frame(minHeight: 44).contentShape(Rectangle())
                    }
                    .buttonStyle(.plain).padding(.horizontal, 20)
                }

                if !why.isEmpty {
                    VStack(alignment: .leading, spacing: 10) {
                        Text(why).font(Look.font(17)).foregroundStyle(Look.quiet)
                        Pill("Try again") { again() }
                    }
                    .padding(.horizontal, 20)
                }

                LazyVGrid(columns: columns, spacing: 20) {
                    ForEach(Array(shelf.books.enumerated()), id: \.element.id) { n, book in
                        Button { open(book) } label: { tile(book) }.buttonStyle(.plain)
                            .onAppear { if n >= shelf.books.count - 9, !busy, why.isEmpty, !shelf.next.isEmpty { more() } }
                    }
                }
                .padding(.horizontal, 20)
                .opacity(busy && !adds && !shelf.books.isEmpty ? 0.45 : 1)

                if busy { ProgressView().tint(Look.sky).frame(maxWidth: .infinity, minHeight: 80) } else if shelf.books.isEmpty, why.isEmpty {
                    Text("Nothing was found.").font(Look.font(17)).foregroundStyle(Look.quiet).padding(.horizontal, 20)
                }
            }
            .padding(.bottom, 100)
        }
        .scrollIndicators(.hidden)
        .scrollDismissesKeyboard(.immediately)
        .onAppear { if shelf.books.isEmpty { again() } }
        .sheet(item: $shown) { book in BookSheet(book: book, home: library != nil).environmentObject(model) }
        .alert("Add your own library", isPresented: $adding) {
            TextField("192.168.0.5:8080/opds", text: $address)
            Button("Add") { add() }
            Button("Cancel", role: .cancel) {}
        } message: { Text("Calibre and many others have an address for reading apps, called OPDS.") }
    }

    private func tile(_ book: StoreBook) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Cover(book: book)
            Text(book.title).font(Look.font(15, .medium)).lineLimit(2)
            Text(book.by).font(Look.font(13)).foregroundStyle(Look.quiet).lineLimit(1)
        }
        .multilineTextAlignment(.leading)
        .frame(maxWidth: .infinity, alignment: .leading)
        .contentShape(Rectangle())
        .accessibilityElement(children: .combine)
    }

    private func open(_ book: StoreBook) {
        guard book.epub.isEmpty, book.deep.isEmpty else { shown = book; return }
        let home = library != nil, before = shelf
        load(then: { trail.append(before) }) { try Catalog.look(book.open, home: home) }
    }

    private func enter(_ one: Library?) {
        library = one; what = ""; trail = []; subject = "Popular"; shelf = Catalog.Shelf()
        again()
    }

    private func again() {
        let url = library?.url ?? Catalog.subjects.first { $0.name == subject }?.url ?? Catalog.gutenberg, home = library != nil
        load { try Catalog.look(url, home: home) }
    }

    private func search() {
        let words = what.trimmingCharacters(in: .whitespaces), here = shelf, home = library != nil
        guard !words.isEmpty else { return again() }
        subject = ""; trail = []
        load { try Catalog.search(here.search.isEmpty && !home ? Catalog.look(Catalog.gutenberg) : here, words, home: home) }
    }

    private func more() {
        let next = shelf.next, home = library != nil, before = shelf.books
        load(adding: true) {
            var page = try Catalog.look(next, home: home)
            let known = Set(before.map(\.id))
            page.books = before + page.books.filter { !known.contains($0.id) }
            if page.books.count == before.count { page.next = "" }
            return page
        }
    }

    private func load(adding: Bool = false, then: @escaping () -> Void = {}, _ work: @escaping () throws -> Catalog.Shelf) {
        turn += 1
        let mine = turn
        adds = adding
        busy = true; why = ""
        DispatchQueue.global(qos: .userInitiated).async {
            let found = Result { try work() }
            DispatchQueue.main.async {
                guard mine == turn else { return }
                busy = false
                switch found {
                case .success(let page): then(); shelf = page
                case .failure(let error): why = error.localizedDescription
                }
            }
        }
    }

    private func add() {
        let typed = address.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !typed.isEmpty else { return }
        // At home there is mostly no https.
        let url = typed.contains("://") ? typed : (URL(string: "https://" + typed).map(Net.isPublic) == true ? "https://" : "http://") + typed
        let one = Library(name: URL(string: url)?.host ?? typed, url: url)
        if !libraries.contains(one) { save(libraries + [one]) }
        enter(one)
    }

    private func save(_ all: [Library]) { kept = (try? JSONEncoder().encode(all)) ?? Data() }
}

/// The book's own cover in colour, or a cloth binding with its title.
struct Cover: View {
    var book: StoreBook

    private static let cloths = [Color(red: 0.55, green: 0.20, blue: 0.22), Color(red: 0.16, green: 0.36, blue: 0.42), Color(red: 0.30, green: 0.40, blue: 0.24),
                                 Color(red: 0.62, green: 0.42, blue: 0.14), Color(red: 0.32, green: 0.26, blue: 0.48), Color(red: 0.20, green: 0.28, blue: 0.48)]

    var body: some View {
        Color.clear.aspectRatio(2 / 3, contentMode: .fit)
            .overlay {
                NetPicture(address: book.cover, side: 500, fill: true) { cloth }
            }
            .clipShape(RoundedRectangle(cornerRadius: 5))
    }

    private var cloth: some View {
        ZStack(alignment: .topLeading) {
            Self.cloths[book.title.unicodeScalars.reduce(0) { ($0 &* 31 &+ Int($1.value)) & 0xffff } % Self.cloths.count]
            Text(book.title).font(Look.font(15, .medium)).foregroundStyle(Look.bone).lineLimit(5).minimumScaleFactor(0.7).padding(10)
        }
    }
}

private struct BookSheet: View {
    @EnvironmentObject var model: AppModel
    @Environment(\.dismiss) private var dismiss
    var book: StoreBook
    var home: Bool

    var body: some View {
        VStack(spacing: 18) {
            Cover(book: book).frame(maxHeight: 300).padding(.top, 34)
            VStack(spacing: 5) {
                Text(book.title).font(Look.font(24)).lineLimit(3)
                Text(book.by).font(Look.font(17)).foregroundStyle(Look.quiet).lineLimit(2)
            }
            .multilineTextAlignment(.center)
            Spacer(minLength: 0)
            Pill("Send to \(model.readerName)", tint: Look.sky, wide: true) {
                let book = book, home = home
                model.take(book.title) { [try Catalog.fetch(book, home: home)] }
                dismiss()
            }
        }
        .padding(.horizontal, 24).padding(.bottom, 16)
        .foregroundStyle(Look.bone)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Look.ink.ignoresSafeArea())
        .presentationDetents([.fraction(0.72), .large])
        .presentationDragIndicator(.visible)
    }
}

// MARK: - Wallpapers

struct MuseumView: View {
    @State private var theme = "Hokusai"
    @State private var what = ""
    @State private var works: [Museum.Work] = []
    /// The page each collection comes to next. One that has no more is gone from here.
    @State private var next: [Museum: Int] = [:]
    @State private var waiting = 0
    @State private var why = ""
    @State private var turn = 0
    @State private var shown: String?

    static let side = 700

    var body: some View {
        ZStack {
            grid
            if shown != nil { WorkFeed(works: works, at: $shown) { more() }.transition(.move(edge: .bottom)) }
        }
        .onAppear { if works.isEmpty { fresh() } }
    }

    private var grid: some View {
        ScrollViewReader { reader in
            ScrollView {
                VStack(alignment: .leading, spacing: 16) {
                    SearchField(prompt: "Search the museums", text: $what) { theme = ""; fresh() }.padding(.horizontal, 20)
                    Chips(names: Museum.themes.map(\.name), chosen: theme, tint: Look.sky) { theme = $0; what = ""; fresh() }
                    HStack(alignment: .top, spacing: 14) {
                        ForEach(0..<2, id: \.self) { side in
                            LazyVStack(spacing: 14) {
                                ForEach(Array(works.enumerated().filter { $0.offset % 2 == side }), id: \.element.id) { n, work in
                                    Button { withAnimation(.easeOut(duration: 0.25)) { shown = work.id } } label: {
                                        Color.clear.aspectRatio(work.shape, contentMode: .fit)
                                            .overlay { NetPicture(address: work.picture, side: Self.side, fill: true) { Look.raised } }
                                            .clipShape(RoundedRectangle(cornerRadius: 8))
                                    }
                                    .buttonStyle(.plain)
                                    .accessibilityLabel("\(work.title), \(work.by)")
                                    .id(work.id)
                                    .onAppear { if n >= works.count - 12 { more() } }
                                }
                            }
                        }
                    }
                    .padding(.horizontal, 20)
                    if !why.isEmpty {
                        VStack(alignment: .leading, spacing: 10) {
                            Text(why).font(Look.font(17)).foregroundStyle(Look.quiet)
                            Pill("Try again") { works.isEmpty ? fresh() : more(again: true) }
                        }
                        .padding(.horizontal, 20)
                    }
                    if waiting > 0 { ProgressView().tint(Look.sky).frame(maxWidth: .infinity, minHeight: 80) } else if works.isEmpty, why.isEmpty {
                        Text("Nothing was found.").font(Look.font(17)).foregroundStyle(Look.quiet).padding(.horizontal, 20)
                    }
                    Text("Free pictures from the Cleveland Museum of Art, the Wellcome Collection and NASA").font(Look.font(14)).foregroundStyle(Look.quiet).padding(.horizontal, 20)
                }
                .padding(.bottom, 100)
            }
            .scrollIndicators(.hidden)
            .scrollDismissesKeyboard(.immediately)
            .onChange(of: shown) { was, now in if now == nil, let was { reader.scrollTo(was, anchor: .center) } }  // back where the swiping ended
        }
    }

    private var asked: [Museum: String] {
        if let known = Museum.themes.first(where: { $0.name == theme }) { return known.ask }
        return Dictionary(uniqueKeysWithValues: Museum.allCases.map { ($0, what) })
    }

    private func fresh() {
        turn += 1
        works = []; waiting = 0; why = ""
        guard theme.isEmpty == false || !what.trimmingCharacters(in: .whitespaces).isEmpty else { theme = Museum.themes[0].name; return fresh() }
        next = asked.mapValues { _ in 0 }
        more()
    }

    /// All collections at once; each one's pictures are shown the moment they are there.
    private func more(again: Bool = false) {
        guard waiting == 0, again || why.isEmpty else { return }
        why = ""
        let mine = turn, before = works.count
        for (museum, page) in next {
            guard let words = asked[museum] else { continue }
            waiting += 1
            DispatchQueue.global(qos: .userInitiated).async {
                let found = Result { try museum.look(words, page: page) }
                DispatchQueue.main.async {
                    guard mine == turn else { return }
                    waiting -= 1
                    switch found {
                    case .success(let new):
                        next[museum] = new.more ? page + 1 : nil
                        let known = Set(works.map(\.id)), added = new.works.filter { !known.contains($0.id) }
                        PictureStore.shared.ahead(added.prefix(12).map(\.picture), side: Self.side)
                        works += added
                        #if DEBUG
                        if UserDefaults.standard.bool(forKey: "picture"), shown == nil { shown = works.dropFirst(4).first?.id }
                        #endif
                    case .failure(let error): why = error.localizedDescription
                    }
                    guard waiting == 0 else { return }
                    // One silent collection does not matter while another one goes on.
                    if works.count > before { why = "" } else if why.isEmpty, !next.isEmpty { more() }
                }
            }
        }
    }
}

/// One picture fills the phone, the next is one swipe up, and there is always a next one.
private struct WorkFeed: View {
    var works: [Museum.Work]
    @Binding var at: String?
    var more: () -> Void

    @State private var here: String?
    /// Begins with the touched picture; those before it are in the grid.
    @State private var start: String?

    private var list: ArraySlice<Museum.Work> { works.drop { $0.id != start } }

    init(works: [Museum.Work], at: Binding<String?>, more: @escaping () -> Void) {
        self.works = works; _at = at; self.more = more
        _here = State(initialValue: at.wrappedValue)
        _start = State(initialValue: at.wrappedValue)
    }

    var body: some View {
        ScrollView(.vertical) {
            LazyVStack(spacing: 0) {
                ForEach(Array(list.enumerated()), id: \.element.id) { n, work in
                    WorkPage(work: work)
                        .containerRelativeFrame([.horizontal, .vertical])
                        .id(work.id)
                        .onAppear {
                            if n >= list.count - 6 { more() }
                            PictureStore.shared.ahead(list.dropFirst(n + 1).prefix(3).map(\.picture), side: MuseumView.side)
                        }
                }
            }
            .scrollTargetLayout()
        }
        .scrollTargetBehavior(.paging)
        .scrollPosition(id: $here)
        .scrollIndicators(.hidden)
        .ignoresSafeArea(edges: .bottom)
        .background(Look.ink.ignoresSafeArea(edges: .bottom))
        #if os(iOS)
        .sensoryFeedback(.selection, trigger: here)
        #endif
        .overlay(alignment: .topLeading) {
            Button { withAnimation(.easeOut(duration: 0.25)) { at = nil } } label: {
                Image(systemName: "chevron.left").font(.system(size: 17, weight: .medium)).foregroundStyle(Look.bone).frame(width: 44, height: 44).background(Look.raised, in: Circle())
            }
            .buttonStyle(.plain).padding(.leading, 16).padding(.top, 6).accessibilityLabel("Back to all pictures")
        }
        .onChange(of: here) { _, now in if let now, at != nil { at = now } }
    }
}

/// In colour as the museum shows it; a touch shows the reader's four greys instead.
private struct WorkPage: View {
    @EnvironmentObject var model: AppModel
    var work: Museum.Work
    @State private var raw: Data?
    @State private var look: Data?
    @State private var grey = false
    @State private var why = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .bottom, spacing: 14) {
                picture.frame(maxWidth: .infinity, maxHeight: .infinity)
                VStack(spacing: 18) {
                    button("moon.fill", "Sleep screen", ready: raw != nil) { send(sleep: true) }
                    button("paperplane.fill", "Send", ready: raw != nil) { send(sleep: false) }
                    button(grey ? "paintpalette.fill" : "circle.lefthalf.filled", grey ? "Colour" : "On reader", ready: true) { grey.toggle() }
                }
                .frame(width: 66)
            }
            Text(work.title).font(Look.font(24, .medium)).lineLimit(2).padding(.top, 16)
            Text(why.isEmpty ? work.by : why).font(Look.font(16)).foregroundStyle(Look.quiet).lineLimit(1).padding(.top, 2)
        }
        .foregroundStyle(Look.bone)
        .padding(.horizontal, 18).padding(.top, 60).padding(.bottom, 112)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .contentShape(Rectangle())
        .task { await fetch() }
    }

    private var picture: some View {
        Group {
            if grey {
                Group { if let look, let image = ControlView.image(look) { image.resizable().scaledToFit() } else { Color.white.overlay { ProgressView().tint(Look.ink) } } }
                    .aspectRatio(3 / 5, contentMode: .fit)
                    .clipShape(RoundedRectangle(cornerRadius: 4))
                    .padding(6).padding(.bottom, 18)
                    .background(.black, in: RoundedRectangle(cornerRadius: 14))
                    .overlay(RoundedRectangle(cornerRadius: 14).strokeBorder(Look.bone.opacity(0.2)))
            } else {
                NetPicture(address: work.picture, side: MuseumView.side) { Look.raised.aspectRatio(work.shape, contentMode: .fit).overlay { ProgressView().tint(Look.sky) } }
                    .clipShape(RoundedRectangle(cornerRadius: 10))
            }
        }
        .contentShape(Rectangle())
        .onTapGesture { grey.toggle() }
        .accessibilityLabel(grey ? "How it looks on the reader" : work.title)
        .accessibilityAddTraits(.isButton)
    }

    private func button(_ icon: String, _ words: String, ready: Bool, action: @escaping () -> Void) -> some View {
        VStack(spacing: 5) {
            Button(action: action) { Image(systemName: icon).font(.system(size: 21, weight: .medium)) }
                .buttonStyle(KeyStyle(shape: .init(cornerRadius: 28), resting: Look.raised, words: Look.sky, lit: Look.bone))
                .frame(width: 56, height: 56)
                .accessibilityLabel(words)
            Text(words).font(Look.font(13, .medium)).multilineTextAlignment(.center).lineLimit(2).accessibilityHidden(true)
        }
        .disabled(!ready).opacity(ready ? 1 : 0.4)
    }

    private var name: String { String(FileFit.fileName(work.title).prefix(60)) + ".jpg" }

    /// Someone who swipes on quickly does not wait for it.
    private func fetch() async {
        guard raw == nil else { return }
        try? await Task.sleep(for: .milliseconds(250))
        guard !Task.isCancelled else { return }
        let url = work.large, name = name
        let made = await withCheckedContinuation { (go: CheckedContinuation<Result<(Data, Data), Error>, Never>) in
            DispatchQueue.global(qos: .userInitiated).async {
                go.resume(returning: Result { () throws -> (Data, Data) in
                    let data = try Kept.data(url)
                    return (data, try FileFit.fit(name: name, data: data).look)
                })
            }
        }
        switch made {
        case .success(let (data, seen)): raw = data; look = seen; why = ""
        case .failure(let error): why = error.localizedDescription
        }
    }

    private func send(sleep: Bool) {
        guard let raw else { return }
        let name = name
        model.take(work.title, sleep: sleep) { [(name, raw)] }
    }
}

// MARK: - Typefaces

/// Every typeface drawn with itself. The files are fetched once and used again for sending.
@MainActor
final class Faces: ObservableObject {
    static let shared = Faces()
    @Published private(set) var known: [String: CTFontDescriptor] = [:]
    private var asked: Set<String> = []

    func want(_ font: FreeFont) {
        guard asked.insert(font.id).inserted else { return }
        DispatchQueue.global(qos: .userInitiated).async {
            let face = (try? font.file()).flatMap(FreeFont.face)
            DispatchQueue.main.async { if let face { self.known[font.id] = face } else { self.asked.remove(font.id) } }
        }
    }
}

struct FontsView: View {
    @EnvironmentObject var model: AppModel
    @ObservedObject private var faces = Faces.shared
    @ScaledMetric private var scale = 1.0
    @State private var asked: Set<String> = []

    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 0) {
                Text("Choose them on the reader under Settings, Reader, Text Settings.").font(Look.font(16)).foregroundStyle(Look.quiet).padding(.bottom, 10)
                ForEach(FreeFont.all) { font in
                    HStack(spacing: 14) {
                        VStack(alignment: .leading, spacing: 4) {
                            Text(font.name).font(type(font, 25))
                            Text(font.about).font(type(font, 17)).foregroundStyle(Look.quiet)
                        }
                        .opacity(faces.known[font.id] == nil ? 0.35 : 1)
                        .animation(.easeOut(duration: 0.2), value: faces.known[font.id] == nil)
                        Spacer(minLength: 0)
                        if asked.contains(font.id) { Image(systemName: "checkmark").foregroundStyle(Look.sky).frame(width: 60).accessibilityLabel("Asked for") } else {
                            Pill("Send") { asked.insert(font.id); model.take(font.name) { try font.fetch() } }.accessibilityLabel("Send \(font.name)")
                        }
                    }
                    .padding(.vertical, 14)
                    .onAppear { faces.want(font) }
                    Rectangle().fill(Look.bone.opacity(0.1)).frame(height: 1)
                }
            }
            .padding(.horizontal, 20).padding(.top, 4).padding(.bottom, 100)
        }
        .scrollIndicators(.hidden)
    }

    private func type(_ font: FreeFont, _ size: CGFloat) -> Font {
        faces.known[font.id].map { Font(CTFontCreateWithFontDescriptor($0, size * scale, nil)) } ?? Look.font(size * 0.85)
    }
}
