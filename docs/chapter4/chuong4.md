# CHƯƠNG 4. ÁP DỤNG MÔ HÌNH VÀ THỰC NGHIỆM CHƯƠNG TRÌNH

Chương này trình bày môi trường công nghệ dùng để triển khai phần mềm mô phỏng lưới điện liên thành phố, thiết kế chi tiết của phân hệ trực quan hóa bản đồ mạng lưới điện (Canvas) và cơ chế biểu diễn trực quan ba thuật toán kinh điển của lý thuyết đồ thị: Kruskal (Kruskal, 1956), Dijkstra (Dijkstra, 1959) và tìm kiếm theo chiều rộng – BFS (Cormen et al., 2022). Phần cuối chương trình bày kết quả kiểm nghiệm bốn kịch bản vận hành, sự cố và bảo trì, đồng thời đánh giá tổng thể chương trình.

## 4.1. Môi trường triển khai

### 4.1.1. Ngôn ngữ lập trình, thư viện và công cụ phát triển

Phần mềm mô phỏng được phát triển dưới dạng ứng dụng máy tính biên dịch gốc (*native desktop application*) nhằm bảo đảm tốc độ thực thi các thuật toán đồ thị và duy trì tốc độ dựng hình ổn định ở mức 60 khung hình/giây (FPS). Các thông số kỹ thuật của môi trường triển khai được tổng hợp tại Bảng 4.1.

**Bảng 4.1.** Cấu hình công nghệ và công cụ phát triển hệ thống mô phỏng

| Thành phần kỹ thuật | Phiên bản / Chuẩn áp dụng | Vai trò trong hệ thống |
|---|---|---|
| Ngôn ngữ lập trình | ISO/IEC 14882:2017 (C++17) | Xây dựng cấu trúc dữ liệu đồ thị, các thuật toán và giao diện hiển thị |
| Trình biên dịch và IDE | Microsoft Visual Studio (MSVC v145/v143, x64) | Biên dịch mã nguồn với các cờ `/std:c++17`, `/utf-8` và gỡ lỗi |
| Thư viện đồ họa | Raylib 6.2 (OpenGL/GLFW) | Khởi tạo ngữ cảnh đồ họa 2D, quản lý `Texture2D`, `Camera2D` và sự kiện |
| Quản lý thư viện phụ thuộc | Microsoft vcpkg (x64-windows) | Tự động liên kết `raylib.lib` và triển khai các thư viện động `raylib.dll`, `glfw3.dll` |
| Quản lý mã nguồn | Git và GitHub | Phân nhánh phát triển độc lập theo từng phân hệ của thành viên |

*Ghi chú:* Chuẩn C++17 được tham chiếu theo tài liệu của Tổ chức Tiêu chuẩn hóa Quốc tế (International Organization for Standardization [ISO], 2017); thư viện đồ họa Raylib do Santamaria (2026) phát triển.

### 4.1.2. Cấu trúc tổ chức chương trình

Kho mã nguồn của dự án được tổ chức theo cấu trúc phân tầng, tách biệt giữa phần xử lý thuật toán (backend), phần giao diện người dùng (frontend), tài nguyên đồ họa (thư mục `assets/`) và tài liệu (thư mục `docs/`):

```text
intercity-power-grid-simulation/
├── intercity-power-grid-simulation.sln     # Solution Visual Studio
├── intercity-power-grid-simulation.vcxproj # Cấu hình dự án C++17, x64
├── src/
│   ├── main.cpp             # Điểm khởi chạy, vòng lặp chính
│   ├── backend/             # Mô hình đồ thị và thuật toán cốt lõi
│   │   ├── graph.h          # Cấu trúc Đỉnh, Cạnh, Đồ thị
│   │   ├── kruskal.h        # Thuật toán Kruskal (cây khung nhỏ nhất)
│   │   ├── dijkstra.h       # Thuật toán Dijkstra (đường đi ngắn nhất)
│   │   └── connectivity.h   # Thuật toán BFS (thành phần liên thông)
│   └── frontend/            # Trực quan hóa và tương tác người dùng
│       ├── canvas.h/.cpp    # Vùng Canvas: bản đồ, lưới điện, thuật toán
│       ├── ui_panel.h/.cpp  # Bảng điều khiển và nhập liệu
│       └── file_io.h/.cpp   # Đọc/ghi tệp dữ liệu mạng lưới điện
├── assets/
│   ├── maps/
│   │   └── vietnam_map.png  # Ảnh nền bản đồ Việt Nam
│   └── icons/
│       ├── city.png         # Biểu tượng thành phố tiêu thụ điện
│       ├── power_station.png # Biểu tượng trạm phát điện
│       └── repair_team.png  # Biểu tượng đội sửa chữa lưu động
└── docs/
    └── chapter4/
        ├── chuong4.md       # Báo cáo Chương 4
        └── images/          # Hình ảnh chụp màn hình thực nghiệm
```

### 4.1.3. Vai trò của backend và frontend trong kiến trúc hệ thống

Hệ thống tuân thủ nguyên tắc tách biệt mối quan tâm (*separation of concerns*) giữa mô hình toán học của đồ thị và lớp hiển thị đồ họa:

- **Vai trò của backend:** Lưu trữ cấu trúc đồ thị $G = (V, E)$, bảo toàn tính toàn vẹn dữ liệu khi thêm, sửa, xóa đỉnh hoặc cạnh và thực thi độc lập ba thuật toán cốt lõi gồm Kruskal, Dijkstra và BFS (Cormen et al., 2022). Backend hoàn toàn độc lập với thư viện Raylib, thuận tiện cho việc kiểm thử đơn vị.
- **Vai trò của frontend (gồm `Canvas`, `UIPanel` và `FileIO`):**
  - Phân hệ `frontend::Canvas` chuyên trách hiển thị trạng thái mạng lưới điện và kết quả thuật toán thông qua các cấu trúc dữ liệu hiển thị trung gian (`CanvasGraphView`, `MSTVisualResult`, `PathVisualResult`, `ConnectivityVisualResult`, `FailureVisualState`). Canvas không tự cài đặt lại bất kỳ thuật toán đồ thị nào.
  - Khi người dùng thao tác trên bản đồ (thêm thành phố, nối đường dây mới hoặc xóa đối tượng), Canvas phát sinh các gói sự kiện (`CanvasEvent`) và hàm gọi ngược (`CanvasCallbacks`) để tầng điều phối kiểm tra tính hợp lệ rồi cập nhật xuống backend.

## 4.2. Thiết kế giao diện mô phỏng

### 4.2.1. Thiết kế tổng thể vùng trực quan hóa Canvas

Giao diện vùng Canvas được thiết kế theo phong cách bảng điều độ hệ thống điện trên nền tối (*dark SCADA theme*), với các đặc điểm chính sau:

- **Không gian màu nền tối:** Sử dụng nền xanh đen đậm, RGB(12, 17, 26), kết hợp lưới tọa độ kỹ thuật hai cấp độ có độ tương phản thấp, giúp làm nổi bật màu trạng thái của các tuyến dây truyền tải, các nút trạm biến áp và tín hiệu nhấp nháy khi xảy ra sự cố.
- **Tương thích khi thay đổi kích thước cửa sổ:** Canvas quản lý khung vẽ thông qua `Viewport` kết hợp chế độ cắt vùng `BeginScissorMode()` của Raylib (Santamaria, 2026). Nhờ đó, khi phóng đại bản đồ ở mức cao hoặc khi ghép chung với bảng điều khiển `UIPanel`, các chi tiết đồ thị không tràn ra ngoài khu vực quy định.
- **Điều hướng góc nhìn bằng `Camera2D`:** Hỗ trợ thu phóng quanh vị trí con trỏ bằng con lăn chuột trong dải tỷ lệ từ 28% đến 450%, kéo trượt bản đồ (*panning*) bằng chuột giữa hoặc chuột phải, và phím tắt R để đưa toàn bộ bản đồ về giữa vùng nhìn.

### 4.2.2. Hiển thị bản đồ Việt Nam và cơ chế bảo toàn tỷ lệ

Tệp ảnh nền `assets/maps/vietnam_map.png` được nạp một lần vào bộ nhớ GPU thông qua hàm `LoadTexture()`, sinh chuỗi ảnh đa độ phân giải bằng `GenTextureMipmaps()` và áp dụng bộ lọc nội suy ba tuyến tính (`TEXTURE_FILTER_TRILINEAR`) để giữ đường nét mượt ở mọi mức thu phóng. Cơ chế hiển thị bản đồ có các đặc điểm sau:

- **Bảo toàn tỷ lệ khung hình:** Khung không gian thế giới `mapWorldBounds_` được tính trực tiếp từ tỷ lệ chiều rộng/chiều cao nguyên bản của ảnh bản đồ, ngăn hiện tượng kéo giãn làm biến dạng hình thể địa lý khi cửa sổ thay đổi tỷ lệ.
- **Ba cơ chế định vị đỉnh:** Canvas ánh xạ vị trí thành phố từ dữ liệu đầu vào theo thứ tự ưu tiên: (a) tọa độ tương đối chuẩn hóa (relX, relY) thuộc đoạn $[0, 1]$ trên khung bản đồ; (b) tọa độ địa lý (vĩ độ, kinh độ) nội suy theo khung `GeoBounds` của tệp dữ liệu; (c) tọa độ không gian thế giới trực tiếp (worldX, worldY).
- **Phương án hiển thị dự phòng:** Khi chưa có tệp ảnh bản đồ trong thư mục tài nguyên, Canvas hiển thị khung lưới kinh – vĩ tuyến dự phòng đúng tỷ lệ và gắn nhãn thông báo tệp ảnh đang thiếu ở góc giao diện, thay vì dùng một ảnh thay thế không chính xác.

### 4.2.3. Biểu diễn đỉnh, cạnh và quy ước màu sắc

Để bảo đảm tính rõ ràng về mặt thị giác, Canvas thực hiện chu trình dựng hình phân lớp theo thứ tự cố định trong mỗi khung hình: (1) nền lưới và bản đồ Việt Nam → (2) các cạnh tuyến điện → (3) các nút thành phố → (4) đội sửa chữa lưu động → (5) nhãn tên thành phố và trọng số cạnh → (6) thẻ thông tin thuật toán, bảng chú giải và hộp thông tin nổi (*tooltip*).

- **Biểu diễn đỉnh:** Mỗi thành phố là một nút tròn có vòng sáng viền ngoài và biểu tượng phân loại ở tâm (`power_station.png` cho nhà máy hoặc trạm trung tâm, `city.png` cho thành phố tiêu thụ). Tên thành phố và mã định danh #ID được đặt trên thẻ nền tối ngay dưới nút.
- **Biểu diễn cạnh và cạnh song song:** Tuyến truyền tải đơn được vẽ bằng đoạn thẳng có độ dày tự điều chỉnh theo tỷ lệ thu phóng. Khi có nhiều tuyến song song nối cùng một cặp thành phố, Canvas tự động tách chúng thành các đường cong Bézier bậc hai đối xứng để không chồng lấp lên nhau.
- **Chống che khuất nhãn trọng số:** Vùng chữ nhật bao quanh các nút và tên thành phố được lưu vào bộ đệm kiểm tra va chạm trước khi vẽ trọng số cạnh. Nhãn khoảng cách (km) tự động dịch sang hai phía pháp tuyến của đường dây, hoặc tạm ẩn khi hai thành phố quá gần nhau ở mức thu nhỏ lớn, bảo đảm tên thành phố luôn đọc được trọn vẹn.

Quy ước màu sắc cho toàn bộ đỉnh và cạnh trên Canvas được trình bày tại Bảng 4.2.

**Bảng 4.2.** Quy ước màu trạng thái của các phần tử đỉnh và cạnh trên vùng Canvas

| Nhóm phần tử | Trạng thái / Vai trò | Màu quy ước | Giá trị RGB | Biểu hiện bổ trợ trên giao diện |
|---|---|---|---|---|
| Đỉnh | Thành phố tiêu thụ bình thường | Xanh dương | (52, 152, 219) | Nút tròn tiêu chuẩn kèm biểu tượng đô thị |
| Đỉnh | Trạm phát điện / Đỉnh trung tâm | Xanh lá | (46, 204, 113) | Nút kích thước lớn hơn kèm biểu tượng tia sét |
| Đỉnh | Đỉnh đang được chọn | Vàng | (241, 196, 15) | Viền trắng sáng và làm sáng nhãn tên |
| Đỉnh | Thành phố/trạm gặp sự cố | Đỏ | (231, 76, 60) | Vòng sáng đỏ co giãn cảnh báo theo chu kỳ |
| Đỉnh | Thành phố có đội sửa chữa đang đến | Cam | (230, 126, 34) | Đánh dấu mục tiêu tiếp cận của đội bảo trì |
| Cạnh | Tuyến truyền tải bình thường | Xám | (132, 146, 166) | Nét liền trung tính (chuyển xám mờ khi bật MST) |
| Cạnh | Tuyến thuộc cây khung nhỏ nhất (MST) | Xanh lá | (46, 204, 113) | Nét dày phát sáng kèm hạt xung điện chuyển động |
| Cạnh | Tuyến đang được chọn | Vàng | (250, 204, 21) | Nét dày viền sáng |
| Cạnh | Tuyến gặp sự cố đứt dây | Đỏ | (239, 68, 68) | Nét đứt nhấp nháy kèm ký hiệu đứt mạch X |
| Cạnh | Tuyến thuộc lộ trình sửa chữa (Dijkstra) | Xanh dương sáng | (56, 189, 248) | Nét sáng kèm mũi tên chỉ hướng di chuyển |

*Ghi chú:* Khi chế độ phân tích thành phần liên thông (BFS) được kích hoạt, mỗi thành phần liên thông được bổ sung một vòng viền định danh ở ngoài cùng, lấy từ bảng 8 màu có độ tương phản cao, để không làm mất màu thể hiện vai trò gốc của đỉnh.

![Hình 4.1](images/canvas_overview.png)

**Hình 4.1.** Giao diện vùng trực quan hóa Canvas khi mạng lưới điện vận hành bình thường

*Ghi chú:* Hình chụp trực tiếp từ phân hệ `frontend::Canvas` (1280 × 760 px), thể hiện các trạm phát điện màu xanh lá (#1, #3, #5, #7), các thành phố tiêu thụ màu xanh dương (#2, #4, #6, #8), đỉnh đang được chọn màu vàng (#3), hai tuyến truyền tải song song được tách cong giữa #3 và #4 (128,0 km và 134,5 km) cùng bảng chú giải màu ở góc dưới bên trái. Khi bổ sung tệp `assets/maps/vietnam_map.png`, ảnh bản đồ địa lý sẽ thay thế khung lưới dự phòng ở trung tâm.

### 4.2.4. Các chức năng tương tác người dùng

Phân hệ Canvas cung cấp sáu nhóm thao tác tương tác trực tiếp bằng chuột và bàn phím:

1. **Chọn và bỏ chọn đỉnh:** Nhấp chuột trái lên một thành phố để chọn và phát sự kiện hiển thị chi tiết; nhấp vào vùng trống để bỏ chọn. Khi di chuột qua một đỉnh hoặc cạnh, hộp thông tin nổi hiển thị mã định danh, tên, vai trò, tọa độ, khoảng cách (km) và trạng thái tuyến.
2. **Kéo thả bố cục hiển thị:** Giữ chuột trái và kéo một thành phố để điều chỉnh vị trí quan sát trên màn hình thông qua bảng ghi đè tạm thời (`displayPosOverrides_`), không làm thay đổi tọa độ địa lý gốc trong cấu trúc dữ liệu của backend.
3. **Thêm thành phố mới (chế độ `InteractionMode::AddCity`):** Nhấp chuột lên một vị trí hợp lệ trên bản đồ để sinh mã định danh mới không trùng lặp (`suggestedNewId`) kèm tọa độ tương đối trên bản đồ, sau đó gửi sự kiện `RequestAddNode` sang lớp quản lý giao diện.
4. **Xóa thành phố (phím Delete hoặc Backspace):** Phát sự kiện `RequestRemoveNode` cho đỉnh đang chọn để backend xóa đỉnh và loại bỏ các cạnh liên thuộc theo đúng quy tắc của đồ thị.
5. **Tạo tuyến truyền tải điện (chế độ `InteractionMode::AddPowerLine`):** Chọn lần lượt đỉnh đầu và đỉnh cuối, trong đó đường nét đứt xem trước di chuyển theo con trỏ chuột; hệ thống tự động ngăn việc tạo cạnh khuyên (cạnh có đỉnh đầu trùng đỉnh cuối).
6. **Xóa tuyến truyền tải:** Cho phép nhấp chọn trực tiếp cả tuyến thẳng lẫn tuyến cong song song, sau đó nhấn Delete hoặc Backspace để phát yêu cầu `RequestRemoveEdge`.

## 4.3. Mô phỏng hoạt động các thuật toán

### 4.3.1. Trực quan hóa thuật toán Kruskal tìm cây khung nhỏ nhất

Trong bài toán thiết kế hạ tầng lưới điện liên thành phố, thuật toán tham lam Kruskal (Kruskal, 1956; Cormen et al., 2022) xác định tập con gồm $|V| - 1$ tuyến truyền tải nối liền toàn bộ các thành phố sao cho không tạo chu trình và tổng chiều dài (chi phí) đường dây là nhỏ nhất. Khi nhận kết quả `MSTVisualResult` từ backend, Canvas tô màu xanh lá các tuyến thuộc cây khung nhỏ nhất (MST) kèm hiệu ứng hạt xung điện chuyển động, làm mờ các tuyến dự phòng ngoài MST về màu xám và tổng hợp số tuyến cùng tổng trọng số trên thẻ thông tin ở góc trên bên phải (Hình 4.2).

![Hình 4.2](images/mst_kruskal.png)

**Hình 4.2.** Trực quan hóa cây khung nhỏ nhất từ kết quả thuật toán Kruskal

*Ghi chú:* Trên cấu hình minh họa gồm 8 đỉnh và 11 cạnh, Canvas làm nổi bật đúng 7 tuyến thuộc cây khung nhỏ nhất với tổng trọng số 848,50 km; các tuyến dư thừa như tuyến song song 134,5 km (#4 – #3), tuyến chéo 162,0 km (#2 – #4), 210,0 km (#3 – #5) và 224,0 km (#5 – #7) được giảm độ sáng.

### 4.3.2. Mô phỏng sự cố lưới điện

Khi xảy ra sự cố do thiên tai hoặc quá tải làm đứt đường dây truyền tải hay hư hỏng trạm biến áp, Canvas tiếp nhận cấu trúc `FailureVisualState` để phát tín hiệu cảnh báo trực quan tức thời: tuyến bị đứt chuyển sang nét đứt màu đỏ nhấp nháy kèm ký hiệu đứt mạch (X) ở giữa đường dây; thành phố trực tiếp gặp sự cố phát vòng sóng đỏ nhấp nháy, còn các thành phố bị ảnh hưởng được bao viền cảnh báo màu cam (Hình 4.3).

![Hình 4.3](images/failure_simulation.png)

**Hình 4.3.** Trực quan hóa tình huống đứt tuyến truyền tải và cảnh báo thành phố bị ảnh hưởng

*Ghi chú:* Sự cố xảy ra đồng thời trên tuyến #108 (118,0 km) và tuyến #110 (224,0 km), phát sinh cảnh báo đỏ tại City Gamma (#6) và cảnh báo ảnh hưởng màu cam tại hai nút phía Nam là Hub South (#7) và City Delta (#8).

### 4.3.3. Trực quan hóa thuật toán Dijkstra điều phối lộ trình đội sửa chữa

Để khắc phục sự cố trong thời gian ngắn nhất, hệ thống sử dụng thuật toán Dijkstra (Dijkstra, 1959; Cormen et al., 2022) trên đồ thị có trọng số không âm nhằm tìm lộ trình ngắn nhất từ trạm trực bảo trì (Dispatch Base) đến vị trí gặp sự cố. Khi nhận `PathVisualResult`, Canvas tô màu xanh dương sáng riêng các cạnh thuộc đường đi ngắn nhất (xử lý đúng cả trường hợp giữa hai đỉnh có nhiều cạnh song song khác trọng số), gắn số thứ tự hành trình 1, 2, 3,… tại từng đỉnh đi qua, hiển thị tổng quãng đường (km) trên thẻ thông tin và tạo hoạt ảnh biểu tượng đội bảo trì (`repair_team.png`) di chuyển dọc theo lộ trình (Hình 4.4).

![Hình 4.4](images/dijkstra_dispatch.png)

**Hình 4.4.** Trực quan hóa lộ trình ngắn nhất điều phối đội sửa chữa bằng thuật toán Dijkstra

*Ghi chú:* Lộ trình từ Dispatch Base (#3) tới điểm sự cố City Gamma (#6) đi qua các đỉnh #3 → #4 → #5 → #6 với tổng quãng đường 391,00 km. Giữa #3 và #4 có hai tuyến song song (128,0 km và 134,5 km), Canvas chỉ tô sáng tuyến ngắn hơn (128,0 km); biểu tượng đội sửa chữa đang di chuyển trên chặng #4 → #5.

### 4.3.4. Trực quan hóa thuật toán BFS xác định các thành phần liên thông

Khi một hoặc nhiều tuyến đường dây đóng vai trò cạnh cầu (*bridge*) bị ngắt khỏi hệ thống, thuật toán tìm kiếm theo chiều rộng BFS (Cormen et al., 2022) được backend thực thi để kiểm tra tính liên thông và liệt kê các thành phần liên thông. Khi nhận `ConnectivityVisualResult`, Canvas bao quanh các đỉnh thuộc từng thành phần liên thông bằng các vòng sáng có màu riêng biệt và hiển thị cảnh báo phân mảnh lưới điện trên thẻ trạng thái nếu số thành phần liên thông lớn hơn 1 (Hình 4.5).

![Hình 4.5](images/bfs_components.png)

**Hình 4.5.** Trực quan hóa các thành phần liên thông bằng thuật toán BFS sau sự cố đứt tuyến

*Ghi chú:* Sau khi cả hai tuyến nối Bắc – Nam (118,0 km và 224,0 km) bị đứt, kết quả BFS chia mạng lưới thành 2 thành phần liên thông: cụm phía Bắc (#1 đến #5, vòng sáng xanh lam) và cụm bị cô lập phía Nam (#6, #7, #8, vòng sáng tím); thẻ trạng thái BFS hiển thị cảnh báo “Alert: Grid partitioned / Area isolated!”.

## 4.4. Các kịch bản thực nghiệm

Phần này xây dựng bốn kịch bản thực nghiệm nhằm kiểm chứng tính đúng đắn của mô hình đồ thị và mức độ trực quan của giao diện. Mỗi bảng kết quả gồm hai cột số liệu: kết quả kiểm thử trên phân hệ Canvas với bộ dữ liệu minh họa và kết quả trên bộ dữ liệu chính thức của nhóm. Thông số của các bộ dữ liệu được trình bày tại Bảng 4.3.

**Bảng 4.3.** Thông số tổng quan của bộ dữ liệu lưới điện đầu vào

| Thông số mô hình | Bộ dữ liệu kiểm thử Canvas | Bộ dữ liệu chính thức |
|---|---|---|
| Tổng số đỉnh (thành phố và trạm điện) | 8 đỉnh | [...] đỉnh |
| Số trạm phát điện / trung tâm điều phối | 4 trạm (#1, #3, #5, #7) | [...] trạm |
| Số thành phố phụ tải tiêu thụ | 4 thành phố (#2, #4, #6, #8) | [...] thành phố |
| Tổng số tuyến truyền tải | 11 tuyến (có 1 cặp tuyến song song) | [...] tuyến |
| Đơn vị trọng số cạnh | Khoảng cách truyền tải (km) | [...] |
| Tệp dữ liệu đầu vào | Cấu hình kiểm thử nội bộ | [...] |

*Ghi chú:* Cột thứ hai là thông số đã chạy kiểm chứng trên phân hệ Canvas; cột thứ ba là số liệu trên bộ dữ liệu tích hợp chính thức.

### 4.4.1. Kịch bản 1: Lưới điện hoạt động bình thường

- **Mục tiêu:** Đánh giá khả năng khởi tạo đồ thị, ánh xạ tọa độ các thành phố lên khung bản đồ, dựng hình các tuyến truyền tải đơn và song song, phản hồi các thao tác thu phóng, kéo trượt, chọn đối tượng và hiển thị hộp thông tin nổi.
- **Dữ liệu đầu vào:** Bộ dữ liệu mạng lưới điện trong đó toàn bộ đỉnh và cạnh đều vận hành bình thường (`LineStatus::Normal`, không có cờ sự cố).
- **Các bước thực hiện:**
  1. Khởi chạy ứng dụng và nạp bộ dữ liệu lưới điện liên thành phố lên vùng Canvas.
  2. Thu phóng bằng con lăn chuột, kéo trượt bản đồ và nhấn phím R để kiểm tra chức năng tự căn chỉnh khung bản đồ.
  3. Di chuyển con trỏ qua các thành phố và đường dây để đối chiếu thông tin hiển thị; chọn một đỉnh trung tâm và thử kéo thả vị trí hiển thị.
- **Kết quả mong đợi:** Các đỉnh và cạnh hiển thị đúng quy ước màu tại Bảng 4.2, bản đồ giữ nguyên tỷ lệ khung hình, nhãn trọng số không chồng lấn lên tên thành phố và tốc độ dựng hình duy trì ổn định ở 60 FPS.
- **Kết quả thực tế:**
  - Trên phân hệ Canvas (Hình 4.1): hiển thị chính xác 8 đỉnh và 11 tuyến dây (cặp tuyến song song #104 và #105 được tách cong đối xứng), sai số ánh xạ tọa độ hai chiều dưới $10^{-4}$, tốc độ khung hình ổn định 60 FPS khi thay đổi kích thước cửa sổ từ 1280 × 720 lên 1440 × 840.
  - Trên bộ dữ liệu tích hợp chính thức: [...].
- **Nhận xét:** Giao diện nền tối và cơ chế tách nhãn giúp sơ đồ lưới điện dễ quan sát, sẵn sàng cho các bước phân tích thuật toán tiếp theo.

### 4.4.2. Kịch bản 2: Tối ưu mạng lưới điện bằng thuật toán Kruskal

- **Mục tiêu:** Kiểm chứng chức năng trực quan hóa cây khung nhỏ nhất nhằm tìm phương án liên kết toàn bộ các thành phố với tổng chiều dài (chi phí) đường dây truyền tải nhỏ nhất.
- **Dữ liệu đầu vào:** Đồ thị vô hướng liên thông có trọng số dương $G = (V, E)$ của mạng lưới điện ở Kịch bản 1.
- **Các bước thực hiện:**
  1. Từ giao diện điều khiển, kích hoạt thuật toán Kruskal trên đồ thị hiện hành.
  2. Backend tính tập cạnh MST cùng tổng trọng số và truyền kết quả sang `Canvas::SetMSTResult()`.
  3. Quan sát các tuyến dây được tô màu xanh lá trên bản đồ và kiểm tra thông số trên thẻ tổng hợp Kruskal.
- **Kết quả mong đợi:** Hệ thống chọn đúng $|V| - 1$ cạnh không tạo chu trình và có tổng trọng số nhỏ nhất, tô sáng màu xanh lá kèm xung điện và làm mờ các tuyến còn lại.
- **Kết quả thực tế:** Kết quả hiển thị được trình bày tại Hình 4.2; thông số định lượng được tổng hợp tại Bảng 4.4.
- **Nhận xét:** Việc biểu diễn MST trên nền các tuyến được làm mờ giúp người vận hành nhận biết ngay các tuyến đóng vai trò trục chính tối ưu và các tuyến đóng vai trò mạch vòng dự phòng.

**Bảng 4.4.** Kết quả thực nghiệm tối ưu mạng lưới điện bằng thuật toán Kruskal (Kịch bản 2)

| Chỉ tiêu đánh giá | Kiểm thử Canvas | Bộ dữ liệu chính thức |
|---|---|---|
| Tổng số cạnh ban đầu | 11 tuyến | [...] tuyến |
| Số cạnh thuộc cây khung nhỏ nhất | 7 tuyến (#101, #102, #104, #106, #108, #109, #111) | [...] tuyến |
| Tổng trọng số toàn mạng ban đầu | 1579,00 km | [...] km |
| Tổng trọng số cây khung nhỏ nhất | 848,50 km | [...] km |
| Tỷ lệ tiết kiệm chiều dài đường dây | 46,26% | [...]% |
| Thời gian thực thi thuật toán (backend) | Không đo (kiểm thử độc lập giao diện) | [...] ms |

*Ghi chú:* Tỷ lệ tiết kiệm được tính theo công thức $(W_{\text{tổng}} - W_{\text{MST}}) / W_{\text{tổng}} \times 100\%$.

### 4.4.3. Kịch bản 3: Tuyến điện gặp sự cố và điều phối đội sửa chữa bằng thuật toán Dijkstra

- **Mục tiêu:** Kiểm tra khả năng cảnh báo trực quan sự cố và tìm lộ trình ngắn nhất để điều động đội kỹ thuật đến điểm hỏng kịp thời bằng thuật toán Dijkstra.
- **Dữ liệu đầu vào:** Đồ thị mạng lưới điện $G = (V, E)$, vị trí xuất phát của đội sửa chữa tại đỉnh nguồn $s$ và vị trí xảy ra sự cố tại đỉnh đích $t$.
- **Các bước thực hiện:**
  1. Kích hoạt trạng thái sự cố tại thành phố hoặc tuyến truyền tải mục tiêu trên vùng mô phỏng.
  2. Chạy thuật toán Dijkstra từ đỉnh trạm bảo trì $s$ tới đỉnh gặp sự cố $t$ trên tập các tuyến khả dụng.
  3. Truyền kết quả lộ trình vào `Canvas::SetShortestPath()`, quan sát đường đi màu xanh dương sáng và hoạt ảnh di chuyển của đội bảo trì.
- **Kết quả mong đợi:** Điểm sự cố nhấp nháy cảnh báo đỏ; các chặng trên đường đi ngắn nhất hiển thị màu xanh dương sáng kèm mũi tên định hướng và số thứ tự hành trình; biểu tượng đội sửa chữa di chuyển đúng hướng và thẻ thông tin hiển thị chính xác tổng khoảng cách.
- **Kết quả thực tế:** Kết quả hiển thị được trình bày tại Hình 4.3 và Hình 4.4; thông số chi tiết được trình bày tại Bảng 4.5.
- **Nhận xét:** Ngay cả khi tồn tại nhiều đường dây song song giữa hai trạm (như cặp #104 và #105), Canvas vẫn phân biệt và chỉ tô sáng đúng tuyến có trọng số nhỏ nhất được thuật toán chọn; hoạt ảnh đội bảo trì giúp mô phỏng sát với thực tế điều độ hiện trường.

**Bảng 4.5.** Kết quả thực nghiệm điều phối đội sửa chữa bằng thuật toán Dijkstra (Kịch bản 3)

| Chỉ tiêu đánh giá | Kiểm thử Canvas | Bộ dữ liệu chính thức |
|---|---|---|
| Trạm xuất phát của đội sửa chữa ($s$) | Dispatch Base (#3) | [...] |
| Địa điểm xảy ra sự cố ($t$) | City Gamma (#6) | [...] |
| Thứ tự các đỉnh trên lộ trình ngắn nhất | #3 → #4 → #5 → #6 | [...] |
| Số chặng di chuyển | 3 chặng (#104, #106, #108) | [...] chặng |
| Tổng quãng đường ngắn nhất | 391,00 km | [...] km |
| Thời gian thực thi thuật toán (backend) | Không đo (kiểm thử độc lập giao diện) | [...] ms |

*Ghi chú:* Tổng quãng đường kiểm thử gồm ba chặng: 128,0 km + 145,0 km + 118,0 km = 391,00 km.

### 4.4.4. Kịch bản 4: Khu vực bị cô lập và xác định thành phần liên thông bằng thuật toán BFS

- **Mục tiêu:** Kiểm chứng khả năng phát hiện sự chia cắt lưới điện và khoanh vùng trực quan các cụm thành phố bị cô lập, mất nguồn cấp khi nhiều tuyến truyền tải trọng yếu gặp sự cố đồng thời.
- **Dữ liệu đầu vào:** Đồ thị mạng lưới điện sau khi loại bỏ các cạnh bị đứt khỏi tập cạnh hoạt động.
- **Các bước thực hiện:**
  1. Thiết lập sự cố đứt đồng thời trên các tuyến truyền tải liên kết giữa hai miền của mạng lưới điện.
  2. Thực thi thuật toán BFS ở backend để xác định các thành phần liên thông.
  3. Truyền kết quả sang `Canvas::SetConnectivityResult()` để hiển thị màu phân vùng quanh các đỉnh và thông điệp cảnh báo trên thẻ trạng thái.
- **Kết quả mong đợi:** Số thành phần liên thông lớn hơn 1, mỗi cụm liên thông mang một vòng màu riêng và hệ thống phát cảnh báo có khu vực bị cô lập.
- **Kết quả thực tế:** Kết quả hiển thị được trình bày tại Hình 4.5; số liệu chi tiết được ghi nhận tại Bảng 4.6.
- **Nhận xét:** Lớp vòng sáng phân vùng của BFS kết hợp hài hòa với màu bên trong từng nút, cho phép người điều hành vừa thấy phạm vi cụm bị cô lập, vừa biết trong cụm đó có trạm phát điện nội bộ (Hub South, #7) có thể cấp điện tạm thời hay không.

**Bảng 4.6.** Kết quả thực nghiệm phân tích thành phần liên thông bằng thuật toán BFS (Kịch bản 4)

| Chỉ tiêu đánh giá | Kiểm thử Canvas | Bộ dữ liệu chính thức |
|---|---|---|
| Các tuyến truyền tải bị ngắt do sự cố | #108 (#5 – #6) và #110 (#5 – #7) | [...] |
| Số thành phần liên thông trước sự cố | 1 (mạng lưới liên thông hoàn toàn) | [...] |
| Số thành phần liên thông sau sự cố | 2 (cảnh báo phân mảnh lưới điện) | [...] |
| Thành phần liên thông chính (cụm 1) | 5 đỉnh (#1, #2, #3, #4, #5) | [...] |
| Khu vực bị cô lập (cụm 2) | 3 đỉnh (#6, #7, #8) | [...] |
| Thời gian thực thi thuật toán (backend) | Không đo (kiểm thử độc lập giao diện) | [...] ms |

*Ghi chú:* Khi các tuyến bị đứt được khôi phục, số thành phần liên thông trở về 1.

## 4.5. Đánh giá chương trình

### 4.5.1. Ưu điểm

- **Tính trực quan cao:** Cách phối màu theo phong cách điều độ lưới điện trên nền tối, kết hợp kích thước nút phân cấp, biểu tượng minh họa, đường cong Bézier cho cạnh song song và các thẻ thông tin tóm tắt giúp người dùng nắm bắt bản chất hoạt động của từng thuật toán mà không cần đọc nhật ký văn bản.
- **Tương tác linh hoạt và an toàn:** Các thao tác thu phóng, kéo bản đồ, chọn đối tượng, xem thông tin nổi và kéo thả vị trí hiển thị đều phản hồi tức thời ở tốc độ 60 FPS, đồng thời bảo vệ dữ liệu tọa độ gốc và ngăn các lỗi thao tác phổ biến như tạo cạnh khuyên hay trùng mã đỉnh.
- **Tính mô-đun hóa và dễ tích hợp:** Nhờ lớp dữ liệu trung gian `CanvasGraphView` cùng cơ chế hàng đợi sự kiện và hàm gọi ngược hai chiều, phân hệ Canvas không phụ thuộc vào cách lưu trữ nội bộ (danh sách kề hay ma trận kề) của lớp `Graph`, giúp việc ghép nối mã nguồn giữa các thành viên diễn ra thuận lợi và an toàn bộ nhớ.

### 4.5.2. Hạn chế

- Phông chữ mặc định của Raylib chỉ hỗ trợ bộ ký tự Latin cơ bản (ASCII); do đó, nếu hiển thị chuỗi tiếng Việt có dấu mà chưa nạp phông chữ TrueType Unicode (.ttf) ở bước khởi tạo chương trình, một số ký tự có dấu sẽ không hiển thị đầy đủ.
- Khi đồ thị mở rộng lên hàng trăm thành phố nằm dày đặc ở mức thu nhỏ toàn cảnh, một phần nhãn khoảng cách sẽ bị cơ chế chống che khuất tự động ẩn; người dùng cần phóng to vùng quan tâm hoặc di chuột qua cạnh để xem chi tiết.

### 4.5.3. Hướng phát triển

- **Diễn hoạt từng bước thực thi thuật toán:** Bổ sung thanh trượt thời gian cho phép xem chậm từng bước xét cạnh của Kruskal (chấp nhận cạnh hoặc loại bỏ do tạo chu trình, sử dụng cấu trúc Disjoint Set Union) và từng bước nới lỏng khoảng cách (*edge relaxation*) của Dijkstra.
- **Mở rộng sang bài toán luồng cực đại và cân bằng phụ tải:** Tận dụng hệ thống đường dây và màu cảnh báo hiện có để tích hợp thuật toán Ford – Fulkerson hoặc Edmonds – Karp, nhằm mô phỏng công suất truyền tải tối đa (MW) và phát hiện hiện tượng quá tải dây dẫn khi chuyển tải điện vòng qua vùng sự cố.

## TÀI LIỆU THAM KHẢO

Cormen, T. H., Leiserson, C. E., Rivest, R. L., & Stein, C. (2022). *Introduction to algorithms* (4th ed.). MIT Press.

Dijkstra, E. W. (1959). A note on two problems in connexion with graphs. *Numerische Mathematik*, *1*(1), 269–271. https://doi.org/10.1007/BF01386390

International Organization for Standardization. (2017). *Programming languages — C++* (ISO/IEC Standard No. 14882:2017). https://www.iso.org/standard/68564.html

Kruskal, J. B. (1956). On the shortest spanning subtree of a graph and the traveling salesman problem. *Proceedings of the American Mathematical Society*, *7*(1), 48–50. https://doi.org/10.1090/S0002-9939-1956-0078686-7

Santamaria, R. (2026). *raylib: A simple and easy-to-use library to enjoy videogames programming* (Version 6.2) [Computer software]. https://www.raylib.com/
